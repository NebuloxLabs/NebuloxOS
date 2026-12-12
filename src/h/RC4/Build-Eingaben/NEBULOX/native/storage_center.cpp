#include "storage_center_ncm.hpp"
#include "application_label.hpp"
#include "game_card_library.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <tuple>

namespace storage_center {
namespace {
constexpr s32 MaxKeys = 8192;
constexpr s32 MaxNsContentsPerTitle = 1024;
constexpr size_t MaxCatalogItems = 8192;
constexpr size_t MaxCatalogFiles = 65536;
constexpr size_t MaxArtworkBytes = 8 * 1024 * 1024;
constexpr u32 DemoFlag = 1;

struct NcmSession {
    Result result = ncmInitialize();
    ~NcmSession() { if (R_SUCCEEDED(result)) ncmExit(); }
};

struct NsSession {
    Result result = nsInitialize();
    ~NsSession() { if (R_SUCCEEDED(result)) nsExit(); }
};

struct Store {
    NcmContentMetaDatabase db{};
    NcmContentStorage storage{};
    ~Store() {
        if (serviceIsActive(&db.s)) ncmContentMetaDatabaseClose(&db);
        if (serviceIsActive(&storage.s)) ncmContentStorageClose(&storage);
    }
};

using FileKey = std::pair<u8, ContentId>;

bool isUpdate(u8 type) {
    return type == NcmContentMetaType_Patch || type == NcmContentMetaType_Delta ||
           type == NcmContentMetaType_DataPatch;
}

std::string lower(std::string value) {
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

Result listKeys(NcmContentMetaDatabase& db, NcmContentMetaType type, NcmContentInstallType install,
                std::vector<NcmContentMetaKey>& out) {
    out.resize(64);
    s32 total = 0, written = 0;
    auto read = [&] {
        return ncmContentMetaDatabaseList(&db, &total, &written, out.data(),
            static_cast<s32>(out.size()), type, 0, 0, std::numeric_limits<u64>::max(), install);
    };
    auto rc = read();
    if (R_FAILED(rc)) return rc;
    if (total < 0 || total > MaxKeys) return Invalid;
    if (static_cast<size_t>(total) > out.size()) {
        out.resize(total);
        rc = read();
        if (R_FAILED(rc)) return rc;
    }
    if (written != total || written < 0 || static_cast<size_t>(written) > out.size()) return Invalid;
    out.resize(written);
    return 0;
}

Item readItem(Store& store, const NcmContentMetaKey& key, u8 location) {
    Item item;
    item.selection.id = key.id;
    item.selection.version = key.version;
    item.selection.type = key.type;
    item.selection.storage = location;
    Metadata meta;
    if (R_FAILED(loadMetadata(store.db, key, meta))) return item;
    item.selection.owner = meta.owner;
    item.selection.digest = meta.digest;
    if (!serviceIsActive(&store.storage.s)) return item;
    bool complete = true, errors = false;
    std::set<ContentId> unique;
    for (const auto& file : meta.files) {
        ContentId id{};
        std::memcpy(id.data(), file.content_id.c, id.size());
        if (!unique.insert(id).second) continue;
        bool present = false;
        if (R_FAILED(ncmContentStorageHas(&store.storage, &present, &file.content_id))) {
            errors = true;
            continue;
        }
        if (!present) { complete = false; continue; }
        s64 size = 0;
        if (R_FAILED(ncmContentStorageGetSizeFromContentId(&store.storage, &size, &file.content_id)) || size < 0) {
            errors = true;
            continue;
        }
        item.present.push_back({id, static_cast<u64>(size)});
        item.bytes += static_cast<u64>(size);
        u64 expected = 0;
        ncmContentInfoSizeToU64(&file, &expected);
        if (expected != static_cast<u64>(size)) complete = false;
    }
    item.measured = (!errors && !meta.files.empty()) || !item.present.empty();
    if (errors || meta.files.empty()) item.status = Status::Unverified;
    else if (key.install_type == NcmContentInstallType_FragmentOnly) item.status = Status::Fragment;
    else if (complete) item.status = Status::Installed;
    else item.status = item.present.empty() ? Status::Missing : Status::Incomplete;
    // A valid catalog can display more items than the deletion service accepts.
    item.canRemove = item.status == Status::Installed && meta.owner &&
                     key.type != NcmContentMetaType_Delta && userId(key.id);
    return item;
}

void readVolume(Snapshot& out, Volume& volume, size_t& filesRead) {
    Store store;
    const auto location = static_cast<NcmStorageId>(volume.id);
    volume.error = ncmOpenContentStorage(&store.storage, location);
    s64 total = 0, free = 0;
    if (!volume.error && R_SUCCEEDED(ncmContentStorageGetTotalSpaceSize(&store.storage, &total)) &&
        R_SUCCEEDED(ncmContentStorageGetFreeSpaceSize(&store.storage, &free)) &&
        total > 0 && free >= 0 && free <= total) {
        volume.total = static_cast<u64>(total);
        volume.free = static_cast<u64>(free);
    }
    auto rc = ncmOpenContentMetaDatabase(&store.db, location);
    if (R_FAILED(rc)) { if (!volume.error) volume.error = rc; return; }
    std::vector<NcmContentMetaKey> keys;
    std::set<std::tuple<u64, u32, u8, u8>> seen;
    for (const auto type : {NcmContentMetaType_Application, NcmContentMetaType_Patch,
            NcmContentMetaType_AddOnContent, NcmContentMetaType_Delta, NcmContentMetaType_DataPatch}) {
        for (const auto install : {NcmContentInstallType_Full, NcmContentInstallType_FragmentOnly}) {
            rc = listKeys(store.db, type, install, keys);
            if (R_FAILED(rc)) { if (!volume.error) volume.error = rc; continue; }
            for (const auto& key : keys) {
                if (key.type != type || key.install_type != install || !userId(key.id)) continue;
                if (!seen.emplace(key.id, key.version, key.type, key.install_type).second) continue;
                if (out.items.size() >= MaxCatalogItems || filesRead >= MaxCatalogFiles) {
                    if (!volume.error) volume.error = Invalid;
                    return;
                }
                auto item = readItem(store, key, volume.id);
                if (item.present.size() > MaxCatalogFiles - filesRead) {
                    if (!volume.error) volume.error = Invalid;
                    return;
                }
                filesRead += item.present.size();
                out.items.push_back(std::move(item));
            }
        }
    }
}

// NS gives the owner and status for registrations that may have no local NCM row.
using CatalogKey = std::tuple<u64, u32, u8, u8>;

CatalogKey catalogKey(const Selection& key) {
    return {key.id, key.version, key.type, key.storage};
}

void confirmOwner(Item& item, u64 owner) {
    if (item.ownershipConflict) return;
    if (!item.selection.owner || item.selection.owner == owner) item.selection.owner = owner;
    else {
        item.ownershipConflict = true;
        item.selection.owner = 0;
        item.canRemove = false;
    }
}

Result catalogNsRecords(Snapshot& out) {
    std::map<CatalogKey, std::vector<size_t>> index;
    std::set<u64> bases;
    for (size_t i = 0; i < out.items.size(); ++i) {
        const auto& key = out.items[i].selection;
        index[catalogKey(key)].push_back(i);
        if (key.type == NcmContentMetaType_Application) bases.insert(key.id);
    }
    auto addRegistration = [&](Selection key, bool versionKnown) {
        if (key.type == NcmContentMetaType_Application) bases.insert(key.id);
        if (key.storage == NcmStorageId_None && versionKnown) {
            bool matched = false;
            const auto first = index.lower_bound(catalogKey(key));
            for (auto it = first; it != index.end(); ++it) {
                const auto& [id, version, type, storage] = it->first;
                if (id != key.id || version != key.version || type != key.type) break;
                if (storage == NcmStorageId_None) continue;
                for (const auto row : it->second) confirmOwner(out.items[row], key.owner);
                matched = true;
            }
            if (matched) return true;
        }
        auto& rows = index[catalogKey(key)];
        if (!rows.empty()) {
            for (const auto row : rows) confirmOwner(out.items[row], key.owner);
            return true;
        }
        if (out.items.size() >= MaxCatalogItems) return false;
        Item item{};
        item.selection = key;
        item.versionKnown = versionKnown;
        item.status = Status::RecordOnly;
        rows.push_back(out.items.size());
        out.items.push_back(std::move(item));
        return true;
    };

    std::set<u64> seen;
    std::array<NsApplicationRecord, 64> apps{};
    std::array<NsApplicationContentMetaStatus, 32> entries{};
    Result firstError = 0;
    for (s32 offset = 0; offset <= MaxKeys; offset += apps.size()) {
        s32 count = 0;
        const auto rc = nsListApplicationRecord(apps.data(), apps.size(), offset, &count);
        if (R_FAILED(rc)) return rc;
        if (count < 0 || count > static_cast<s32>(apps.size()) || offset + count > MaxKeys) return Invalid;
        for (s32 i = 0; i < count; ++i) {
            const u64 owner = apps[i].application_id;
            if (!userId(owner) || !seen.insert(owner).second) continue;
            for (s32 page = 0; page <= MaxNsContentsPerTitle; page += entries.size()) {
                s32 written = 0;
                const auto read = nsListApplicationContentMetaStatus(owner, page, entries.data(), entries.size(), &written);
                if (R_FAILED(read) || written < 0 || written > static_cast<s32>(entries.size()) ||
                    page + written > MaxNsContentsPerTitle) {
                    if (!firstError) firstError = R_FAILED(read) ? read : Invalid;
                    break;
                }
                for (s32 j = 0; j < written; ++j) {
                    const auto& entry = entries[j];
                    if (!userType(entry.meta_type) || !userId(entry.application_id) ||
                        ((entry.meta_type == NcmContentMetaType_Application) != (entry.application_id == owner))) continue;
                    const auto location = entry.storageID;
                    if (!localStorage(location) && location != NcmStorageId_GameCard &&
                        location != NcmStorageId_None && location != NcmStorageId_Any) continue;
                    const u8 storage = location == NcmStorageId_Any ? static_cast<u8>(NcmStorageId_None) : location;
                    if (!addRegistration({entry.application_id, owner, entry.version, entry.meta_type, storage}, true))
                        return Invalid;
                }
                if (written < static_cast<s32>(entries.size())) break;
            }
            if (!bases.contains(owner) &&
                !addRegistration({owner, owner, 0, NcmContentMetaType_Application, NcmStorageId_None}, false))
                return Invalid;
        }
        if (count < static_cast<s32>(apps.size())) return firstError;
    }
    return Invalid;
}

struct CardBases {
    std::set<u64> mounted;
    std::vector<game_card_library::TitleId> remembered;
    bool readable = false;
};

CardBases readCardBases() {
    CardBases cards;
    cards.remembered = game_card_library::catalog().remembered;
    bool inserted = false;
    if (R_FAILED(nsIsGameCardInserted(&inserted))) return cards;
    if (!inserted) {
        cards.readable = true;
        return cards;
    }
    std::array<u64, 64> ids{};
    s32 count = 0;
    if (R_FAILED(nsListApplicationIdOnGameCard(ids.data(), ids.size(), &count)) ||
        count < 1 || count > static_cast<s32>(ids.size())) return cards;
    cards.readable = true;
    for (s32 i = 0; i < count; ++i)
        if (userId(ids[i])) cards.mounted.insert(ids[i]);
    return cards;
}

void namesAndArtwork(Snapshot& out, bool loadArtwork, bool nsAvailable, const CardBases& cards) {
    struct Name { std::string text, version; bool demo = false, game = false; };
    std::map<u64, Name> names;
    std::set<u64> installedBases, incompleteBases;
    for (const auto& item : out.items) {
        const auto& key = item.selection;
        if (key.type != NcmContentMetaType_Application || !localStorage(key.storage)) continue;
        if (item.status == Status::Installed) installedBases.insert(key.id);
        else if (item.status != Status::Missing) incompleteBases.insert(key.id);
    }
    auto control = loadArtwork && nsAvailable ? std::make_unique<NsApplicationControlData>() : nullptr;
    size_t iconBytes = 0;
    for (auto& item : out.items) {
        const auto owner = item.selection.owner;
        item.ownerInstalled = installedBases.contains(owner);
        const bool remembered = std::ranges::binary_search(cards.remembered, owner);
        if (owner) {
            if (item.ownerInstalled) item.base = BaseState::Local;
            else if (cards.mounted.contains(owner)) item.base = BaseState::MountedCard;
            else if (remembered) item.base = BaseState::RememberedCard;
            else if (incompleteBases.contains(owner))
                item.base = BaseState::Incomplete;
            else if (out.complete && cards.readable) item.base = BaseState::Missing;
        }
        if (!owner || !loadArtwork) continue;
        auto [it, fresh] = names.try_emplace(owner);
        if (fresh) {
            u64 size = 0;
            bool hasArtwork = false;
            if (control && R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage, owner,
                                                       control.get(), sizeof(*control), &size)) &&
                size >= sizeof(control->nacp) && size <= sizeof(*control)) {
                NacpLanguageEntry* language = nullptr;
                if (R_SUCCEEDED(nacpGetLanguageEntry(&control->nacp, &language)) && language)
                    it->second.text.assign(language->name, strnlen(language->name, sizeof(language->name)));
                it->second.version.assign(control->nacp.display_version,
                                          strnlen(control->nacp.display_version, sizeof(control->nacp.display_version)));
                it->second.demo = (control->nacp.attribute_flag & DemoFlag) != 0;
                // NCM identifies loadable applications, not game genres. Use
                // the NACP demo/rating evidence only for display filters.
                it->second.game = it->second.demo || std::ranges::any_of(control->nacp.rating_age,
                    [](s8 rating) { return rating >= 0; });
                const size_t jpegBytes = size - sizeof(control->nacp);
                if (iconBytes + jpegBytes <= MaxArtworkBytes &&
                    application_label::coverDimensions(control->icon, jpegBytes)) {
                    out.artwork.push_back({owner, {control->icon, control->icon + jpegBytes}});
                    iconBytes += jpegBytes;
                    hasArtwork = true;
                }
            }
            std::optional<game_card_library::Metadata> card;
            if (remembered && (it->second.text.empty() || (!hasArtwork && iconBytes < MaxArtworkBytes)))
                card = game_card_library::read(owner);
            if (it->second.text.empty() && card) it->second.text = card->name;
            if (it->second.text.empty()) it->second.text = application_label::name(owner).name;
            if (!hasArtwork && iconBytes < MaxArtworkBytes) {
                auto jpeg = card && !card->cover.empty() ? std::move(card->cover) : application_label::cover(owner);
                if (!jpeg.empty() && jpeg.size() <= MaxArtworkBytes - iconBytes) {
                    iconBytes += jpeg.size();
                    out.artwork.push_back({owner, std::move(jpeg)});
                }
            }
        }
        item.name = it->second.text;
        item.displayVersion = it->second.version;
        item.demo = it->second.demo;
        item.game = it->second.game;
    }
}
} // namespace

Result loadMetadata(NcmContentMetaDatabase& db, const NcmContentMetaKey& key, Metadata& out) {
    if (!userType(key.type) || !userId(key.id)) return Invalid;
    u64 size = 0;
    auto rc = ncmContentMetaDatabaseGetSize(&db, &size, &key);
    if (R_FAILED(rc)) return rc;
    if (size < sizeof(NcmContentMetaHeader) || size > MaxMetadata) return Invalid;
    std::vector<u8> blob(size);
    u64 read = 0;
    rc = ncmContentMetaDatabaseGet(&db, &key, &read, blob.data(), blob.size());
    if (R_FAILED(rc)) return rc;
    if (read != size) return Invalid;
    NcmContentMetaHeader header{};
    std::memcpy(&header, blob.data(), sizeof(header));
    const size_t offset = sizeof(header) + header.extended_header_size;
    if (offset > size || header.content_count > MaxFiles ||
        offset + header.content_count * sizeof(NcmContentInfo) +
            header.content_meta_count * sizeof(NcmContentMetaInfo) > size) return Invalid;
    const auto* extension = blob.data() + sizeof(header);
    if (key.type == NcmContentMetaType_Application) out.owner = key.id;
    if (key.type == NcmContentMetaType_Patch || key.type == NcmContentMetaType_AddOnContent ||
        key.type == NcmContentMetaType_DataPatch) {
        const size_t ownerOffset = key.type == NcmContentMetaType_DataPatch
            ? offsetof(NcmDataPatchMetaExtendedHeader, application_id) : 0;
        const size_t minSize = key.type == NcmContentMetaType_Patch ? sizeof(NcmPatchMetaExtendedHeader) :
            key.type == NcmContentMetaType_DataPatch ? sizeof(NcmDataPatchMetaExtendedHeader) :
            sizeof(NcmLegacyAddOnContentMetaExtendedHeader);
        if (header.extended_header_size >= minSize)
            std::memcpy(&out.owner, extension + ownerOffset, sizeof(out.owner));
        if (!userId(out.owner) || out.owner == key.id) out.owner = 0;
    }
    out.files.resize(header.content_count);
    if (header.content_count)
        std::memcpy(out.files.data(), blob.data() + offset, out.files.size() * sizeof(NcmContentInfo));
    sha256CalculateHash(out.digest.data(), blob.data(), blob.size());
    return 0;
}

Snapshot scan(bool loadArtwork) {
    Snapshot out{};
    out.volumes = {{{NcmStorageId_SdCard}, {NcmStorageId_BuiltInUser}}};
    const NcmSession session;
    if (R_SUCCEEDED(session.result)) {
        size_t filesRead = 0;
        for (auto& volume : out.volumes) readVolume(out, volume, filesRead);
        out.error = out.volumes[0].error ? out.volumes[0].error : out.volumes[1].error;
    } else out.error = session.result;
    const NsSession ns;
    const auto nsResult = R_SUCCEEDED(ns.result) ? catalogNsRecords(out) : ns.result;
    if (!out.error) out.error = nsResult;
    out.complete = !out.error;
    const auto cards = R_SUCCEEDED(ns.result) ? readCardBases() : CardBases{};
    namesAndArtwork(out, loadArtwork, R_SUCCEEDED(ns.result), cards);
    out.totals = summarize(out.items);
    return out;
}

Totals summarize(const std::vector<Item>& items, u64 owner) {
    struct Usage { u64 bytes = 0; unsigned categories = 0; };
    std::map<FileKey, Usage> usage;
    std::set<u64> titles, addons;
    Totals result{};
    for (const auto& item : items) {
        const auto& key = item.selection;
        if (owner && key.owner != owner) continue;
        if (item.status == Status::Installed) {
            if (key.type == NcmContentMetaType_Application) titles.insert(key.id);
            if (key.type == NcmContentMetaType_AddOnContent) addons.insert(key.id);
        }
        const unsigned category = key.type == NcmContentMetaType_Application ? 1 : isUpdate(key.type) ? 2 : 4;
        for (const auto& file : item.present) {
            auto& used = usage[{key.storage, file.id}];
            used.bytes = std::max(used.bytes, file.bytes);
            used.categories |= category;
        }
    }
    for (const auto& [key, used] : usage) {
        static_cast<void>(key);
        result.all += used.bytes;
        if (used.categories == 1) result.base += used.bytes;
        else if (used.categories == 2) result.update += used.bytes;
        else if (used.categories == 4) result.dlc += used.bytes;
        else result.shared += used.bytes;
    }
    result.titles = static_cast<unsigned>(titles.size());
    result.addons = static_cast<unsigned>(addons.size());
    return result;
}

std::vector<std::size_t> browse(const Snapshot& snapshot, Filter filter, Sort sort,
                                std::uint8_t location, const std::string& query) {
    std::vector<std::size_t> rows;
    const auto needle = lower(query);
    for (size_t i = 0; i < snapshot.items.size(); ++i) {
        const auto& item = snapshot.items[i];
        const auto& key = item.selection;
        if (location && key.storage != location) continue;
        if (filter == Filter::Games && (key.type != NcmContentMetaType_Application || !item.game)) continue;
        if (filter == Filter::Apps && (key.type != NcmContentMetaType_Application || item.game)) continue;
        if (filter == Filter::Updates && !isUpdate(key.type)) continue;
        if (filter == Filter::Dlc && key.type != NcmContentMetaType_AddOnContent) continue;
        if (filter == Filter::Unassigned && (item.base == BaseState::Local ||
            item.base == BaseState::MountedCard || item.base == BaseState::RememberedCard)) continue;
        if (!needle.empty() && lower(item.name).find(needle) == std::string::npos &&
            lower(hexId(key.id)).find(needle) == std::string::npos &&
            (!key.owner || lower(hexId(key.owner)).find(needle) == std::string::npos)) continue;
        rows.push_back(i);
    }
    auto weight = [&](const Item& item) {
        const auto t = item.selection.type;
        if (sort == Sort::Base && t != NcmContentMetaType_Application) return u64{0};
        if (sort == Sort::Update && !isUpdate(t)) return u64{0};
        if (sort == Sort::Dlc && t != NcmContentMetaType_AddOnContent) return u64{0};
        return item.bytes;
    };
    std::sort(rows.begin(), rows.end(), [&](size_t left, size_t right) {
        const auto& a = snapshot.items[left];
        const auto& b = snapshot.items[right];
        if (sort == Sort::Name || sort == Sort::NameReverse) {
            const auto fa = lower(a.name), fb = lower(b.name);
            if (fa.empty() != fb.empty()) return !fa.empty();
            if (fa != fb) return sort == Sort::Name ? fa < fb : fa > fb;
        } else {
            if (a.measured != b.measured) return a.measured;
            const auto wa = weight(a), wb = weight(b);
            if (wa != wb) return sort == Sort::Smallest ? wa < wb : wa > wb;
        }
        return std::tie(a.selection.id, a.selection.storage, a.selection.version) <
               std::tie(b.selection.id, b.selection.storage, b.selection.version);
    });
    return rows;
}

std::string hexId(std::uint64_t id) {
    char text[17]{};
    std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(id));
    return text;
}

const char* typeName(u8 type) {
    switch (type) {
        case NcmContentMetaType_Application: return "Basisspiel / Anwendung";
        case NcmContentMetaType_Patch: return "Update";
        case NcmContentMetaType_AddOnContent: return "Zusatzinhalt";
        case NcmContentMetaType_Delta: return "Update-Fragment";
        case NcmContentMetaType_DataPatch: return "DLC-Update";
        default: return "Unbekannt";
    }
}

const char* stateName(Status status) {
    switch (status) {
        case Status::Installed: return "Installiert";
        case Status::Incomplete: return "Teilweise vorhanden";
        case Status::Missing: return "Inhaltsdateien fehlen";
        case Status::Fragment: return "Installationsfragment";
        case Status::Unverified: return "Metadaten ungeprüft";
        case Status::RecordOnly: return "Nur Systemeintrag";
    }
    return "Unbekannt";
}

const char* volumeName(u8 location) {
    if (location == NcmStorageId_SdCard) return "microSD";
    if (location == NcmStorageId_BuiltInUser) return "Interner Speicher";
    if (location == NcmStorageId_GameCard) return "Spielkarte";
    return "Speicherort nicht bestätigt";
}

const char* baseStateName(BaseState state) {
    switch (state) {
        case BaseState::Local: return "Basis vorhanden";
        case BaseState::MountedCard: return "Spielkarte eingelegt";
        case BaseState::RememberedCard: return "Spielkarten-Titel";
        case BaseState::Incomplete: return "Basis unvollständig";
        case BaseState::Missing: return "Basis fehlt";
        case BaseState::Unknown: return "Basis nicht bestätigt";
    }
    return "Unbekannt";
}

} // namespace storage_center
