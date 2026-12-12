#include "management.hpp"
#include "storage_center_ncm.hpp"

#include <switch.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include <utility>

namespace management {
namespace {
constexpr Result Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result NoApplicationProcess = MAKERESULT(15, 1);
constexpr size_t MaxFiles = 256;
constexpr u64 MaxMetadataSize = 1024 * 1024;

struct Record {
    NcmContentMetaKey key;
    u8 storage;
    u8 padding[7];
};
static_assert(sizeof(Record) == 24);

struct NsManager {
    Service service{};
    ~NsManager() { serviceClose(&service); }
};

struct NcmServices {
    bool opened = false;
    NcmContentMetaDatabase database{};
    NcmContentStorage storage{};
    ~NcmServices() {
        if (serviceIsActive(&storage.s)) ncmContentStorageClose(&storage);
        if (serviceIsActive(&database.s)) ncmContentMetaDatabaseClose(&database);
        if (opened) ncmExit();
    }

    Result open(NcmStorageId id) {
        auto rc = ncmInitialize();
        if (R_FAILED(rc)) return rc;
        opened = true;
        rc = ncmOpenContentMetaDatabase(&database, id);
        return R_FAILED(rc) ? rc : ncmOpenContentStorage(&storage, id);
    }
};

bool localStorage(u8 id) {
    return id == NcmStorageId_BuiltInUser || id == NcmStorageId_SdCard;
}

bool sameRegistration(const Record& a, const Record& b) {
    return a.storage == b.storage && a.key.id == b.key.id && a.key.version == b.key.version &&
           a.key.type == b.key.type && a.key.install_type == b.key.install_type;
}

bool sameRecord(const Record& record, const InstalledContent& target) {
    return record.storage == target.storage && record.key.id == target.id &&
        record.key.version == target.version && record.key.type == target.type &&
        record.key.install_type == NcmContentInstallType_Full;
}

Result readRecords(Service& manager, u64 title, std::vector<Record>& records, bool allowEmpty = false) {
    s32 total = 0;
    auto rc = nsCountApplicationContentMeta(title, &total);
    if (R_FAILED(rc)) return rc;
    if (total < 0 || total > static_cast<s32>(MaxInstalledContents) || (!total && !allowEmpty)) return Invalid;
    if (!total) { records.clear(); return 0; }
    records.resize(static_cast<size_t>(total) + 1);
    const struct { u64 offset; u64 application; } input{0, title};
    s32 read = 0;
    rc = serviceDispatchInOut(&manager, 17, input, read,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
        .buffers = {{records.data(), records.size() * sizeof(Record)}});
    if (R_FAILED(rc)) return rc;
    if (read != total) return Invalid;
    records.resize(static_cast<size_t>(read));
    return 0;
}

Result publishRecords(Service& manager, u64 title, const std::vector<Record>& records) {
    // IApplicationManagerInterface commands 16/17/27 and Installed event 3.
    const struct { u8 event; u8 padding[7]; u64 application; } input{3, {}, title};
    return serviceDispatchIn(&manager, 16, input,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_In},
        .buffers = {{records.data(), records.size() * sizeof(Record)}});
}

RemovalResult failure(const char* message, Result result) {
    return {message, result};
}

Result requireClosedApplication();

RemovalResult removeRecord(Service* manager, u64 application, const Record& record,
                           const std::vector<Record>& before, const std::vector<Record>& remaining,
                           const storage_center::Selection* expected = nullptr) {
    const auto& key = record.key;
    NcmServices ncm;
    auto rc = ncm.open(static_cast<NcmStorageId>(record.storage));
    if (R_FAILED(rc)) return failure("Installationsspeicher öffnen", rc);
    u64 size = 0;
    rc = ncmContentMetaDatabaseGetSize(&ncm.database, &size, &key);
    if (R_FAILED(rc) || !size || size > MaxMetadataSize)
        return failure("Inhaltsmetadaten prüfen", R_FAILED(rc) ? rc : Invalid);
    std::vector<u8> metadata(size);
    u64 read = 0;
    rc = ncmContentMetaDatabaseGet(&ncm.database, &key, &read, metadata.data(), size);
    if (R_FAILED(rc) || read != size) return failure("Inhaltsmetadaten sichern", R_FAILED(rc) ? rc : Invalid);

    std::vector<NcmContentInfo> files(MaxFiles + 1);
    s32 count = 0;
    rc = ncmContentMetaDatabaseListContentInfo(&ncm.database, &count, files.data(), static_cast<s32>(files.size()), &key, 0);
    if (R_FAILED(rc) || count < 0 || count > static_cast<s32>(MaxFiles) ||
        (count == 0 && key.install_type == NcmContentInstallType_Full))
        return failure("Inhaltsdateien prüfen", R_FAILED(rc) ? rc : Invalid);
    std::vector<NcmContentId> ids;
    ids.reserve(static_cast<size_t>(count));
    for (s32 i = 0; i < count; ++i) {
        const auto id = files[i].content_id;
        if (std::none_of(ids.begin(), ids.end(), [&](const auto& old) {
                return std::memcmp(&old, &id, sizeof(id)) == 0;
            })) ids.push_back(id);
    }

    if (expected) {
        storage_center::Digest digest{};
        sha256CalculateHash(digest.data(), metadata.data(), metadata.size());
        if (digest != expected->digest || !sameRecord(record,
                {expected->id, expected->version, expected->type, expected->storage}))
            return failure("Inhaltsmetadaten haben sich seit der Auswahl geändert.", Invalid);

        storage_center::Metadata verified;
        rc = storage_center::loadMetadata(ncm.database, key, verified);
        if (R_FAILED(rc) || verified.digest != digest || verified.owner != expected->owner ||
            verified.files.empty() || verified.files.size() != static_cast<size_t>(count))
            return failure("Inhalt oder Zuordnung nicht eindeutig bestätigt.", R_FAILED(rc) ? rc : Invalid);
        for (s32 i = 0; i < count; ++i) {
            if (std::memcmp(&files[i], &verified.files[i], sizeof(NcmContentInfo)) != 0)
                return failure("Content-IDs haben sich seit der Auswahl geändert.", Invalid);
            s64 actual = 0;
            u64 declared = 0;
            ncmContentInfoSizeToU64(&files[i], &declared);
            rc = ncmContentStorageGetSizeFromContentId(&ncm.storage, &actual, &files[i].content_id);
            if (R_FAILED(rc) || actual < 0 || static_cast<u64>(actual) != declared)
                return failure("Inhalt ist nicht vollständig installiert.", R_FAILED(rc) ? rc : Invalid);
        }
    }

    if (expected) {
        rc = requireClosedApplication();
        if (R_FAILED(rc)) return failure("Beende das laufende Spiel vor der Deinstallation.", rc);
    }
    if (manager) {
        std::vector<Record> current;
        rc = readRecords(*manager, application, current);
        if (R_FAILED(rc)) return failure("Titelregistrierung erneut prüfen", rc);
        const bool same = std::is_permutation(before.begin(), before.end(), current.begin(), current.end(),
                                              sameRegistration);
        if (!same) return failure("Die installierten Inhalte haben sich inzwischen geändert.", Invalid);

        rc = serviceDispatchIn(manager, 27, application);
        if (R_FAILED(rc)) return failure("Titelregistrierung aktualisieren", rc);
        if (!remaining.empty()) {
            rc = publishRecords(*manager, application, remaining);
            if (R_FAILED(rc)) {
                const auto restore = publishRecords(*manager, application, before);
                return R_FAILED(restore) ? failure("Titelregistrierung konnte nicht wiederhergestellt werden", restore)
                                         : failure("Titelregistrierung wiederhergestellt", rc);
            }
        }
    }
    rc = ncmContentMetaDatabaseRemove(&ncm.database, &key);
    if (R_SUCCEEDED(rc)) {
        rc = ncmContentMetaDatabaseCommit(&ncm.database);
        if (R_FAILED(rc)) {
            auto restore = ncmContentMetaDatabaseSet(&ncm.database, &key, metadata.data(), size);
            if (R_SUCCEEDED(restore)) restore = ncmContentMetaDatabaseCommit(&ncm.database);
            if (R_FAILED(restore)) return failure("Inhaltsmetadaten konnten nicht wiederhergestellt werden", restore);
        }
    }
    if (R_FAILED(rc)) {
        if (!manager) return failure("NCM-Inhaltsregistrierung entfernen", rc);
        const auto removed = remaining.empty() ? Result{0} : serviceDispatchIn(manager, 27, application);
        const auto restore = R_FAILED(removed) ? removed : publishRecords(*manager, application, before);
        return R_FAILED(restore) ? failure("Titelregistrierung konnte nicht wiederhergestellt werden", restore)
                                 : failure("Inhaltsregistrierung wiederhergestellt", rc);
    }

    // Preserve files referenced by any remaining NCM entry on this storage.
    std::array<bool, MaxFiles> orphaned{};
    if (!ids.empty())
        rc = ncmContentMetaDatabaseLookupOrphanContent(&ncm.database, orphaned.data(), ids.data(), static_cast<s32>(ids.size()));
    if (R_FAILED(rc)) return {"Inhalt entfernt. Speicherbereinigung unvollständig.", rc, true};
    for (size_t i = 0; i < ids.size(); ++i) {
        if (!orphaned[i]) continue;
        bool present = false;
        rc = ncmContentStorageHas(&ncm.storage, &present, &ids[i]);
        if (R_SUCCEEDED(rc) && present) rc = ncmContentStorageDelete(&ncm.storage, &ids[i]);
        if (R_FAILED(rc)) return {"Inhalt entfernt. Speicherbereinigung unvollständig.", rc, true};
    }
    if (expected) {
        bool stillRegistered = true;
        rc = ncmContentMetaDatabaseHas(&ncm.database, &stillRegistered, &key);
        if (R_FAILED(rc) || stillRegistered)
            return {"Deinstallation konnte nicht bestätigt werden.", R_FAILED(rc) ? rc : Invalid, true};
        if (manager && !remaining.empty()) {
            std::vector<Record> reread;
            rc = readRecords(*manager, application, reread, true);
            if (R_FAILED(rc) || !std::is_permutation(remaining.begin(), remaining.end(),
                                                    reread.begin(), reread.end(), sameRegistration))
                return {"Verbleibende NS-Zuordnung konnte nicht bestätigt werden.", R_FAILED(rc) ? rc : Invalid, true};
        }
    }
    // Drop cached control data after changing a title's update.
    if (manager) serviceDispatchIn(manager, 404, application);
    return {"Inhalt deinstalliert.", 0, true};
}

RemovalResult removePart(Service& manager, const RemovalRequest& request, const std::vector<Record>& before) {
    const auto matches = [&](const auto& record) { return sameRecord(record, *request.content); };
    auto remaining = before;
    if (std::erase_if(remaining, matches) != 1 || remaining.empty())
        return failure("Auswahl hat sich geändert. Bitte erneut auswählen.", Invalid);
    const auto target = std::find_if(before.begin(), before.end(), matches);
    return removeRecord(&manager, request.application, *target, before, remaining);
}

bool eligibleLocalRecord(const Record& record, u64 application) {
    if (record.key.install_type != NcmContentInstallType_Full &&
        record.key.install_type != NcmContentInstallType_FragmentOnly) return false;
    switch (record.key.type) {
        case NcmContentMetaType_Application: return record.key.id == application;
        case NcmContentMetaType_Patch:
        case NcmContentMetaType_AddOnContent:
        case NcmContentMetaType_Delta:
        case NcmContentMetaType_DataPatch: return true;
        default: return false;
    }
}

RemovalResult removeComplete(Service& manager, u64 application, std::vector<Record> current) {
    std::vector<Record> installed;
    bool localBase = false;
    for (const auto& record : current) {
        if (record.storage == NcmStorageId_GameCard || record.storage == NcmStorageId_None) continue;
        if (!localStorage(record.storage) || !eligibleLocalRecord(record, application))
            return failure("Ein Inhalt ist keiner lokalen Spielinstallation zugeordnet.", Invalid);
        localBase |= record.key.type == NcmContentMetaType_Application &&
                     record.key.install_type == NcmContentInstallType_Full;
        if (std::any_of(installed.begin(), installed.end(), [&](const auto& existing) {
                return sameRegistration(existing, record);
            })) return failure("Titelregistrierung enthält doppelte Einträge.", Invalid);
        installed.push_back(record);
    }
    if (!localBase) return failure("Für dieses Spiel ist kein lokales Basisspiel installiert.", Invalid);

    // Use the same scoped deletion that handles individual updates and DLC.
    // Keep the base until the remaining pieces have been removed.
    std::stable_partition(installed.begin(), installed.end(), [](const auto& record) {
        return record.key.type != NcmContentMetaType_Application;
    });
    Result cleanupError = 0;
    bool changed = false;
    for (const auto& record : installed) {
        auto remaining = current;
        std::erase_if(remaining, [&](const auto& entry) { return sameRegistration(entry, record); });
        if (std::none_of(remaining.begin(), remaining.end(), [](const auto& entry) { return localStorage(entry.storage); }))
            std::erase_if(remaining, [](const auto& entry) { return entry.storage == NcmStorageId_None; });
        auto result = removeRecord(&manager, application, record, current, remaining);
        if (!result.changed) {
            if (changed) {
                result.message = "Spiel teilweise deinstalliert. " + result.message;
                result.changed = true;
            }
            return result;
        }
        if (R_FAILED(result.result) && R_SUCCEEDED(cleanupError)) cleanupError = result.result;
        changed = true;
        current = std::move(remaining);
    }
    if (R_FAILED(cleanupError)) return {"Spiel entfernt. Speicherbereinigung unvollständig.", cleanupError, true};
    return {"Spiel deinstalliert.", 0, true};
}
Result listApplications(std::vector<u64>& apps) {
    constexpr s32 MaxApplicationRecords = 8192;
    std::array<NsApplicationRecord, 64> batch{};
    const auto batchSize = static_cast<s32>(batch.size());
    for (s32 offset = 0; offset <= MaxApplicationRecords; offset += batchSize) {
        s32 read = 0;
        const auto rc = nsListApplicationRecord(batch.data(), static_cast<s32>(batch.size()), offset, &read);
        if (R_FAILED(rc)) return rc;
        if (read < 0 || read > static_cast<s32>(batch.size()) || offset + read > MaxApplicationRecords)
            return Invalid;
        for (s32 i = 0; i < read; ++i) {
            const auto id = batch[i].application_id;
            if (storage_center::userId(id)) apps.push_back(id);
        }
        if (read < static_cast<s32>(batch.size())) {
            std::sort(apps.begin(), apps.end());
            return std::adjacent_find(apps.begin(), apps.end()) == apps.end() ? 0 : Invalid;
        }
    }
    return Invalid;
}

Result findRegistration(Service& manager, const storage_center::Selection& selection,
                        std::vector<Record>& ownerRecords, bool& registered) {
    std::vector<u64> apps;
    auto rc = listApplications(apps);
    if (R_FAILED(rc)) return rc;
    const InstalledContent content{selection.id, selection.version, selection.type, selection.storage};
    const auto matches = [&](const Record& record) { return sameRecord(record, content); };
    for (const auto id : apps) {
        std::vector<Record> records;
        rc = readRecords(manager, id, records, true);
        if (R_FAILED(rc)) return rc;
        if (std::ranges::any_of(records, [&](const Record& record) {
            return record.key.id == selection.id && record.key.version == selection.version &&
                record.key.type == selection.type && record.storage == selection.storage &&
                record.key.install_type != NcmContentInstallType_Full;
        })) return Invalid;
        const auto count = std::count_if(records.begin(), records.end(), matches);
        if (count && (id != selection.owner || count != 1)) return Invalid;
        if (id == selection.owner) {
            registered = count == 1;
            ownerRecords = std::move(records);
        }
    }
    return 0;
}

Result requireClosedApplication() {
    auto rc = pmdmntInitialize();
    if (R_FAILED(rc)) return rc;
    u64 pid = 0;
    rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    if (rc == NoApplicationProcess || (R_SUCCEEDED(rc) && !pid)) return 0;
    return R_FAILED(rc) ? rc : Invalid;
}

bool supportedSelection(const storage_center::Selection& key) {
    return storage_center::localStorage(key.storage) && storage_center::userId(key.id) &&
           storage_center::userId(key.owner) && storage_center::userType(key.type) &&
           key.type != NcmContentMetaType_Delta &&
           ((key.type == NcmContentMetaType_Application) == (key.id == key.owner));
}

RemovalResult removeStorageItem(Service& manager, const storage_center::Selection& selection) {
    if (R_FAILED(requireClosedApplication())) return failure("Beende das laufende Spiel vor der Deinstallation.", Invalid);
    std::vector<Record> before;
    bool registered = false;
    auto rc = findRegistration(manager, selection, before, registered);
    if (R_FAILED(rc)) return failure("NS-Zuordnung konnte nicht eindeutig geprüft werden.", rc);

    Record target{{selection.id, selection.version, selection.type, NcmContentInstallType_Full, {}},
                  selection.storage, {}};
    auto remaining = before;
    if (registered)
        std::erase_if(remaining, [&](const Record& record) { return sameRegistration(record, target); });
    auto result = removeRecord(registered ? &manager : nullptr, selection.owner, target, before, remaining, &selection);
    if (!result.changed || R_FAILED(result.result)) return result;

    // The last registration can disappear entirely. Recheck through the same
    // bounded NS scan instead of treating an empty app record as a read error.
    std::vector<Record> finalRecords;
    bool exists = false;
    rc = findRegistration(manager, selection, finalRecords, exists);
    if (R_FAILED(rc) || exists || !std::is_permutation(remaining.begin(), remaining.end(),
                                            finalRecords.begin(), finalRecords.end(), sameRegistration))
        return {"Deinstallation konnte nicht bestätigt werden.", R_FAILED(rc) ? rc : Invalid, true};
    return result;
}
} // namespace

RemovalResult removeStorageContents(const storage_center::Request& request) {
    if (request.selection.empty() || request.selection.size() > MaxInstalledContents ||
        (!request.whole && request.selection.size() != 1) ||
        !std::ranges::all_of(request.selection, supportedSelection))
        return failure("Dieser Inhalt ist nicht deinstallierbar.", Invalid);
    if (R_FAILED(requireClosedApplication())) return failure("Beende das laufende Spiel vor der Deinstallation.", Invalid);

    if (request.whole) {
        const auto owner = request.selection.front().owner;
        const auto snapshot = storage_center::scan(false);
        std::vector<storage_center::Selection> available;
        for (const auto& item : snapshot.items) {
            if (item.selection.owner != owner) continue;
            if (!item.canRemove) return failure("Die Software enthält nicht eindeutig entfernbare Bestandteile.", Invalid);
            available.push_back(item.selection);
        }
        if (!snapshot.complete || !std::is_permutation(available.begin(), available.end(),
                                                      request.selection.begin(), request.selection.end()))
            return failure("Die installierten Inhalte haben sich inzwischen geändert.", Invalid);
    }

    NsManager manager;
    auto rc = nsGetApplicationManagerInterface(&manager.service);
    if (R_FAILED(rc)) return failure("Titelverwaltung öffnen", rc);
    auto targets = request.selection;
    std::stable_partition(targets.begin(), targets.end(), [](const auto& entry) {
        return entry.type != NcmContentMetaType_Application;
    });
    bool changed = false;
    for (const auto& target : targets) {
        auto result = removeStorageItem(manager.service, target);
        if (R_FAILED(result.result) || !result.changed) {
            if (changed) result.message = "Software teilweise deinstalliert. " + result.message;
            result.changed |= changed;
            return result;
        }
        changed = true;
    }
    return {request.whole ? "Software deinstalliert." : "Inhalt deinstalliert.", 0, changed};
}

bool removable(const InstalledContent& content) {
    return localStorage(content.storage) &&
        (content.type == NcmContentMetaType_Patch || content.type == NcmContentMetaType_AddOnContent ||
         content.type == NcmContentMetaType_DataPatch);
}

RemovalResult removeInstalledContent(const RemovalRequest& request) {
    if (!request.application || (request.content && !removable(*request.content)))
        return failure("Dieser Inhalt ist nicht deinstallierbar.", Invalid);

    u64 pid = 0;
    auto rc = pmdmntInitialize();
    if (R_FAILED(rc)) return failure("Spielprozess konnte nicht geprüft werden", rc);
    rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    if (R_SUCCEEDED(rc) && pid) return {"Beende das laufende Spiel vor der Deinstallation."};
    if (R_FAILED(rc) && rc != NoApplicationProcess) return failure("Spielprozess konnte nicht geprüft werden", rc);

    NsManager manager;
    rc = nsGetApplicationManagerInterface(&manager.service);
    if (R_FAILED(rc)) return failure("Titelverwaltung öffnen", rc);
    std::vector<Record> records;
    rc = readRecords(manager.service, request.application, records);
    if (R_FAILED(rc)) return failure("Installierte Inhalte konnten nicht erneut geprüft werden", rc);
    if (request.content) return removePart(manager.service, request, records);

    return removeComplete(manager.service, request.application, std::move(records));
}
} // namespace management
