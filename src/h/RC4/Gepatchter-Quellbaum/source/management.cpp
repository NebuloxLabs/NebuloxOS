#include "sd_paths.hpp"
#include "management.hpp"
#include "management_format.hpp"

#include <switch.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <utility>

namespace management {
namespace {
constexpr size_t MaxResults = 96;
constexpr size_t MaxDirectoryEntries = 160;

std::string hex(u64 value) {
    char text[17]{};
    std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(value));
    return text;
}

std::string resultMessage(const char* action, Result result) {
    char code[16]{};
    std::snprintf(code, sizeof(code), "0x%08X", result);
    return std::string(action) + " · " + code;
}

struct LocalEntry {
    std::string name;
    std::uint64_t size;
    bool directory;
};

struct Directory {
    std::vector<LocalEntry> entries;
    bool failed = false;
    bool limited = false;
};

Directory readDirectory(const std::string& path) {
    Directory result;
    DIR* directory = opendir(path.c_str());
    if (!directory) {
        result.failed = errno != ENOENT;
        return result;
    }
    for (size_t read = 0; read <= MaxDirectoryEntries; ++read) {
        errno = 0;
        const dirent* entry = readdir(directory);
        if (!entry) {
            result.failed |= errno != 0;
            break;
        }
        if (read == MaxDirectoryEntries) {
            result.limited = true;
            break;
        }
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        struct stat info{};
        if (stat((path + "/" + name).c_str(), &info) != 0) {
            result.failed = true;
            continue;
        }
        if (S_ISREG(info.st_mode) || S_ISDIR(info.st_mode))
            result.entries.push_back({name, static_cast<std::uint64_t>(std::max<off_t>(0, info.st_size)), S_ISDIR(info.st_mode)});
    }
    closedir(directory);
    std::sort(result.entries.begin(), result.entries.end(), [](const LocalEntry& a, const LocalEntry& b) {
        return a.name < b.name;
    });
    return result;
}

std::string extension(const std::string& file) {
    const auto dot = file.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string value = file.substr(dot);
    for (char& c : value)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

void add(Report& report, std::string name, std::string summary) {
    if (report.entries.size() >= MaxResults) {
        report.limited = true;
        return;
    }
    report.entries.push_back({std::move(name), std::move(summary)});
}

const char* storageName(u8 id) {
    switch (id) {
        case NcmStorageId_GameCard: return "Gamecard";
        case NcmStorageId_BuiltInUser: return "Interner Speicher";
        case NcmStorageId_SdCard: return "microSD";
        default: return "Speicher unbekannt";
    }
}

const char* contentType(u8 type) {
    switch (type) {
        case NcmContentMetaType_Application: return "Basisspiel";
        case NcmContentMetaType_Patch: return "Update";
        case NcmContentMetaType_AddOnContent: return "DLC";
        case NcmContentMetaType_DataPatch: return "DLC-Update";
        default: return "Weiterer Inhalt";
    }
}

std::string profileName(AccountUid uid, bool accountOpen) {
    if (!accountOpen) return "Benutzerprofil";
    AccountProfile profile{};
    if (R_FAILED(accountGetProfile(&profile, uid))) return "Benutzerprofil";
    AccountProfileBase base{};
    const auto result = accountProfileGet(&profile, nullptr, &base);
    accountProfileClose(&profile);
    return R_SUCCEEDED(result) && base.nickname[0]
        ? std::string(base.nickname, strnlen(base.nickname, sizeof(base.nickname))) : "Benutzerprofil";
}
} // namespace

const char* title(Section section) {
    switch (section) {
        case Section::Overview: return "Game Management";
        case Section::Cheats: return "Cheats";
        case Section::Updates: return "Updates installieren";
        case Section::Saves: return "Speicherdaten";
        case Section::Contents: return "Deinstallieren";
        case Section::Mods: return "Mods";
        case Section::Storage: return "Speicherverwaltung";
    }
    return "";
}

const char* unavailable(Section section) {
    switch (section) {
        case Section::Cheats: return "Aktivieren / Deaktivieren · Noch nicht verfügbar";
        case Section::Updates: return "Installation · Noch nicht verfügbar";
        case Section::Saves: return "Sicherung auf microSD";
        case Section::Contents: return "Installierte Inhalte";
        case Section::Mods: return "LayeredFS · ExeFS · IPS";
        case Section::Overview:
        case Section::Storage: return "";
    }
    return "";
}

Report cheats(std::uint64_t application) {
    Report report;
    auto view = shared_cheats::load(application);
    report.message = view.message;
    report.limited = view.limited;
    report.entries.reserve(view.entries.size());
    for (const auto& entry : view.entries)
        report.entries.push_back({entry.name, "Build-ID " + entry.build});
    report.cheatView = std::move(view);
    return report;
}

Report updates(std::uint64_t application, const std::string& displayVersion, std::string_view sdRoot) {
    Report report;
    const auto& paths = sdRoot == "sdmc:" ? nebulox::sd::layout() :
        (nebulox::sd::centralLayout(sdRoot) ? nebulox::sd::Central : nebulox::sd::Legacy);
    const auto path = nebulox::sd::onVolume(sdRoot, paths.updates) + "/" + hex(application);
    const auto folder = readDirectory(path);
    report.limited = folder.limited;
    report.message = "Installiert: " + (displayVersion.empty() ? std::string("Version unbekannt") : displayVersion);
    if (folder.failed) report.message += " · SD-Ordner nicht lesbar";
    else if (folder.entries.empty()) report.message += " · Kein lokales Paket im Titelordner";

    for (const auto& entry : folder.entries) {
        if (entry.directory) continue;
        const auto ext = extension(entry.name);
        if (ext != ".cnmt" && ext != ".nsp" && ext != ".nsz" && ext != ".xci" && ext != ".xcz") continue;
        if (report.entries.size() >= MaxResults) {
            report.limited = true;
            break;
        }
        std::array<std::uint8_t, 0x104> prefix{};
        std::unique_ptr<FILE, decltype(&fclose)> file(fopen((path + "/" + entry.name).c_str(), "rb"), fclose);
        if (!file) {
            add(report, entry.name, "Datei nicht lesbar");
            continue;
        }
        const auto count = fread(prefix.data(), 1, prefix.size(), file.get());
        const std::span<const std::uint8_t> data(prefix.data(), count);
        if (ext == ".cnmt") {
            const auto meta = inspectPatch(data, entry.size, application);
            if (meta) add(report, entry.name, "Patch-Metadaten · " + hex(meta->id) + " · v" + std::to_string(meta->version));
            else add(report, entry.name, "Keine passenden Patch-Metadaten erkannt");
        } else {
            add(report, entry.name, hasPackageHeader(ext, data, entry.size)
                ? "Containerkopf erkannt · Titel und Version ungeprüft" : "Containerkopf ungültig oder unbekannt");
        }
    }
    if (report.entries.empty() && !folder.entries.empty()) report.message += " · Keine erkannten Kandidaten";
    return report;
}

Report saves(std::uint64_t application) {
    Report report;
    FsSaveDataInfoReader reader{};
    FsSaveDataFilter filter{};
    filter.filter_by_application_id = true;
    filter.filter_by_save_data_type = true;
    filter.attr.application_id = application;
    filter.attr.save_data_type = FsSaveDataType_Account;
    Result rc = hosversionAtLeast(6, 0, 0)
        ? fsOpenSaveDataInfoReaderWithFilter(&reader, FsSaveDataSpaceId_User, &filter)
        : fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User);
    if (R_FAILED(rc)) {
        report.message = resultMessage("Speicherdatenzugriff verweigert oder nicht verfügbar", rc);
        return report;
    }
    const bool accounts = R_SUCCEEDED(accountInitialize(AccountServiceType_Application));
    std::array<FsSaveDataInfo, 16> batch{};
    for (int page = 0; page < 32; ++page) {
        if (page == 31) report.limited = true;
        s64 count = 0;
        rc = fsSaveDataInfoReaderRead(&reader, batch.data(), batch.size(), &count);
        if (R_FAILED(rc) || count == 0) break;
        if (count < 0 || count > static_cast<s64>(batch.size())) {
            rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
            break;
        }
        for (s64 i = 0; i < count; ++i) {
            const auto& entry = batch[i];
            if (entry.application_id != application || entry.save_data_type != FsSaveDataType_Account ||
                entry.save_data_space_id != FsSaveDataSpaceId_User || entry.save_data_index != 0 ||
                entry.save_data_rank != FsSaveDataRank_Primary || !accountUidIsValid(&entry.uid)) continue;
            if (report.entries.size() == MaxResults) break;
            const SaveKey key{entry.save_data_id, entry.uid.uid[0], entry.uid.uid[1]};
            const auto backups = findSaveBackups(application, key);
            const auto status = !backups.manual.empty() ? "Backup vorhanden" :
                (!backups.safety.empty() ? "Sicherheitskopie vorhanden" : "Noch kein Backup");
            report.entries.push_back({profileName(entry.uid, accounts),
                "Profil …" + hex(entry.uid.uid[0]).substr(8) + " · " + status, {}, key, backups, {}, {}, entry.size});
        }
        if (report.entries.size() == MaxResults) {
            report.limited = true;
            break;
        }
        if (count < static_cast<s64>(batch.size())) break;
    }
    if (accounts) accountExit();
    fsSaveDataInfoReaderClose(&reader);
    if (R_FAILED(rc)) report.message = resultMessage("Speicherdaten konnten nicht vollständig gelesen werden", rc);
    else report.message = report.entries.empty() ? "Keine zugänglichen Benutzer-Spielstände." : "Wähle das Profil für Backup oder Wiederherstellung.";
    return report;
}

Report contents(std::uint64_t application) {
    Report report;
    ContentSummary summary;
    std::set<u64> dlc;
    bool localBase = false;
    std::array<NsApplicationContentMetaStatus, 16> batch{};
    for (int offset = 0; offset <= static_cast<int>(MaxInstalledContents); offset += batch.size()) {
        s32 count = 0;
        const Result result = nsListApplicationContentMetaStatus(application, offset, batch.data(), batch.size(), &count);
        if (R_FAILED(result) || count < 0 || count > static_cast<s32>(batch.size())) {
            report.message = R_FAILED(result) ? resultMessage("Inhaltsabfrage nicht verfügbar", result)
                                              : "System meldet eine ungültige Inhaltsliste.";
            return report;
        }
        for (int i = 0; i < count; ++i) {
            const auto& entry = batch[i];
            const bool installed = entry.storageID == NcmStorageId_SdCard ||
                                   entry.storageID == NcmStorageId_BuiltInUser ||
                                   entry.storageID == NcmStorageId_GameCard;
            if (installed && entry.meta_type == NcmContentMetaType_Patch)
                summary.update = std::max(summary.update.value_or(0), entry.version);
            else if (installed && entry.meta_type == NcmContentMetaType_AddOnContent)
                dlc.insert(entry.application_id);
            if (report.entries.size() == MaxInstalledContents) {
                report.limited = true;
                report.message = "Zu viele Inhalte für eine vollständige Prüfung.";
                return report;
            }
            const bool local = entry.storageID == NcmStorageId_SdCard || entry.storageID == NcmStorageId_BuiltInUser;
            localBase |= local && entry.meta_type == NcmContentMetaType_Application &&
                         entry.application_id == application;
            report.entries.push_back({contentType(entry.meta_type),
                hex(entry.application_id) + " · v" + std::to_string(entry.version) + " · " + storageName(entry.storageID),
                InstalledContent{entry.application_id, entry.version, entry.meta_type, entry.storageID}});
        }
        if (count < static_cast<s32>(batch.size())) break;
    }
    summary.dlc = static_cast<unsigned>(dlc.size());
    report.content = summary;
    report.canRemoveGame = localBase;
    report.message = report.entries.empty() ? "Keine zugänglichen installierten Inhalte."
                                            : "Wähle ein Update, einen DLC oder das gesamte Spiel.";
    return report;
}

Report mods(std::uint64_t application, std::string_view sdRoot) {
    Report report;
    for (auto& package : mod_manager::installed({application, {}, {}}, sdRoot)) {
        Entry entry{package.name, package.detail};
        entry.package = std::move(package);
        report.entries.push_back(std::move(entry));
    }
    for (const auto kind : {ModKind::RomFs, ModKind::RomFsImage, ModKind::ExeFs, ModKind::ExeFsPackage}) {
        const auto state = modState(application, kind, sdRoot);
        if (state == ModState::Missing) continue;
        const bool managed = std::ranges::any_of(report.entries, [&](const Entry& entry) {
            return entry.package && entry.package->managed && entry.package->state == mod_manager::State::Enabled &&
                ((kind == ModKind::RomFs && entry.package->kind == mod_package::Kind::RomFs) ||
                 (kind == ModKind::ExeFs && entry.package->kind == mod_package::Kind::ExeFs));
        });
        if (managed) continue;
        const char* detail = "Datei oder Ordner nicht verfügbar";
        if (state == ModState::Enabled) detail = "Aktiv · A  Deaktivieren";
        else if (state == ModState::Disabled) detail = "Deaktiviert · A  Aktivieren";
        else if (state == ModState::Conflict) detail = "Aktive und deaktivierte Kopie vorhanden";
        report.entries.push_back({modName(kind), detail, {}, {}, {}, ModEntry{kind, state}});
    }
    report.message = report.entries.empty() ? "Keine zugeordneten Mods. Für globale IPS-Patches zuerst das Spiel starten."
                                            : "Änderungen gelten ab dem nächsten Spielstart.";
    return report;
}

Report overview(std::uint64_t application) {
    auto report = contents(application);
    StartStatus status;
    const auto cheats = shared_cheats::load(application);
    status.liveCheats = cheats.liveEnabledCount;
    if (!status.liveCheats && !cheats.limited && std::ranges::any_of(cheats.entries, [](const auto& entry) {
            return entry.startupEnabled.has_value();
        })) {
        status.startupCheats = static_cast<unsigned>(std::ranges::count_if(cheats.entries, [](const auto& entry) {
            return entry.startupEnabled == true;
        }));
    }

    struct stat sd{};
    if (::stat("sdmc:/", &sd) == 0 && S_ISDIR(sd.st_mode)) {
        const auto configured = mods(application);
        const auto enabled = static_cast<unsigned>(std::ranges::count_if(configured.entries, [](const Entry& entry) {
            return (entry.mod && entry.mod->state == ModState::Enabled) ||
                (entry.package && entry.package->state == mod_manager::State::Enabled &&
                 (entry.package->managed || !entry.package->experimental));
        }));
        const auto unavailable = std::ranges::any_of(configured.entries, [](const Entry& entry) {
            return (entry.mod && (entry.mod->state == ModState::Unavailable || entry.mod->state == ModState::Conflict)) ||
                (entry.package && (entry.package->state == mod_manager::State::Conflict ||
                                   (!entry.package->managed && entry.package->experimental)));
        });
        if (enabled || !unavailable) status.enabledMods = enabled;
    }
    report.startStatus = status;
    return report;
}
} // namespace management
