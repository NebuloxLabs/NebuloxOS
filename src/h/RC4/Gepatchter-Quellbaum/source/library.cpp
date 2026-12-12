#include "library.hpp"
#include "flow_motion.hpp"
#include "application_label.hpp"
#include "game_card_library.hpp"
#include "home_session.hpp"

#include <SDL_image.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>
#include <utility>

namespace {

std::span<const u8> readControlData(Title& title, NsApplicationControlData& buffer) {
    u64 size = 0;
    const Result rc = nsGetApplicationControlData(
        NsApplicationControlSource_Storage, title.id, &buffer, sizeof(buffer), &size);
    std::span<const u8> image;
    if (R_SUCCEEDED(rc) && size >= sizeof(buffer.nacp) && size <= sizeof(buffer)) {
        const auto& metadata = buffer.nacp;
        // Titles with startup account restrictions retain Horizon's user selector.
        title.localProfileSelection = metadata.startup_user_account <= 1 &&
                                      !metadata.required_network_service_license_on_launch;
        NacpLanguageEntry* entry = nullptr;
        if (R_SUCCEEDED(nacpGetLanguageEntry(&buffer.nacp, &entry)) && entry) {
            if (entry->name[0]) title.name.assign(entry->name, strnlen(entry->name, sizeof(entry->name)));
            title.publisher.assign(entry->author, strnlen(entry->author, sizeof(entry->author)));
        }
        const auto& version = buffer.nacp.display_version;
        title.version.assign(version, strnlen(version, sizeof(version)));
        const auto iconSize = size - offsetof(NsApplicationControlData, icon);
        if (application_label::coverDimensions(buffer.icon, iconSize)) image = {buffer.icon, iconSize};
    }
    return image;
}

void rememberMountedTitle(u64 id, NsApplicationControlData& buffer) {
    Title title;
    title.id = id;
    const auto liveCover = readControlData(title, buffer);
    const auto cached = application_label::name(id);
    game_card_library::Metadata metadata{
        title.name.empty() ? cached.name : title.name,
        title.publisher.empty() ? cached.publisher : title.publisher,
        title.version.empty() ? cached.version : title.version,
        liveCover.empty() ? application_label::cover(id) : std::vector<u8>(liveCover.begin(), liveCover.end())
    };
    if (!game_card_library::remember(id, std::move(metadata)))
        native_home::logLifecycle("gamecard-library-save-failed", "title=%016llX", static_cast<unsigned long long>(id));
}

bool hasInstalledBase(u64 title) {
    std::array<NsApplicationContentMetaStatus, 16> records{};
    constexpr auto batchSize = static_cast<s32>(records.size());
    for (s32 offset = 0; offset < 2048; offset += batchSize) {
        s32 count = 0;
        const Result rc = nsListApplicationContentMetaStatus(title, offset, records.data(), batchSize, &count);
        if (R_FAILED(rc) || count < 0 || count > batchSize) return false;
        for (s32 i = 0; i < count; ++i) {
            const auto& entry = records[i];
            if (entry.application_id == title && entry.meta_type == NcmContentMetaType_Application &&
                (entry.storageID == NcmStorageId_SdCard || entry.storageID == NcmStorageId_BuiltInUser)) return true;
        }
        if (count < batchSize) break;
    }
    return false;
}

bool hasOnlyDependentContent(u64 title) {
    std::array<NsApplicationContentMetaStatus, 16> records{};
    constexpr auto MaxRecords = 2048;
    constexpr auto batchSize = static_cast<s32>(records.size());
    bool foundDependent = false;
    for (s32 offset = 0; offset < MaxRecords; offset += batchSize) {
        s32 count = 0;
        const Result rc = nsListApplicationContentMetaStatus(title, offset, records.data(), batchSize, &count);
        if (R_FAILED(rc) || count < 0 || count > batchSize) return false;
        for (s32 i = 0; i < count; ++i) {
            const auto& entry = records[i];
            if (entry.meta_type == NcmContentMetaType_Application) return false;
            const bool local = entry.storageID == NcmStorageId_SdCard ||
                               entry.storageID == NcmStorageId_BuiltInUser;
            if (local && (entry.meta_type == NcmContentMetaType_Patch ||
                          entry.meta_type == NcmContentMetaType_AddOnContent ||
                          entry.meta_type == NcmContentMetaType_DataPatch)) foundDependent = true;
        }
        if (count < batchSize) return foundDependent;
    }
    return false;
}
} // namespace

GameCardSnapshot readGameCard() {
    bool mounted = false;
    const Result nsResult = nsIsGameCardInserted(&mounted);
    if (R_SUCCEEDED(nsResult) && mounted) {
        std::array<u64, 64> ids{};
        s32 count = 0;
        const Result rc = nsListApplicationIdOnGameCard(ids.data(), ids.size(), &count);
        if (R_FAILED(rc)) return {GameCardState::Unreadable, rc, {}};
        if (count < 0 || count > static_cast<s32>(ids.size()))
            return {GameCardState::Unreadable, MAKERESULT(Module_Libnx, LibnxError_BadInput), {}};

        GameCardSnapshot card{GameCardState::Unreadable, 0, {}};
        for (s32 i = 0; i < count; ++i)
            if (ids[i] && std::ranges::find(card.titles, ids[i]) == card.titles.end()) card.titles.push_back(ids[i]);
        if (!card.titles.empty()) card.state = GameCardState::Ready;
        return card;
    }

    // The device and NS can disagree while a newly inserted card is mounting.
    FsDeviceOperator device{};
    const Result open = fsOpenDeviceOperator(&device);
    bool inserted = false;
    Result deviceResult = open;
    if (R_SUCCEEDED(open)) {
        deviceResult = fsDeviceOperatorIsGameCardInserted(&device, &inserted);
        fsDeviceOperatorClose(&device);
    }
    if (R_SUCCEEDED(deviceResult) && inserted) return {GameCardState::Unreadable, nsResult, {}};
    if (R_SUCCEEDED(nsResult)) return {GameCardState::Absent, 0, {}};
    return {GameCardState::Unknown, nsResult, {}};
}

Library::Library(SDL_Renderer* renderer, std::optional<GameCardSnapshot> card)
    : renderer_(renderer), result_(nsInitialize()), serviceOpen_(R_SUCCEEDED(result_)) {
    const auto catalog = game_card_library::catalog();
    knownCards_.assign(catalog.remembered.begin(), catalog.remembered.end());
    const auto append = [](auto& list, u64 id) {
        if (std::ranges::find(list, id) == list.end()) list.push_back(id);
    };
    if (!serviceOpen_) {
        gameCard_.result = result_;
        ids_.assign(knownCards_.begin(), knownCards_.end());
        cardOnly_ = ids_;
        return;
    }
    gameCard_ = card ? std::move(*card) : readGameCard();
    for (const auto id : gameCard_.titles) append(knownCards_, id);
    rememberGameCard(gameCard_);
    for (const auto id : knownCards_)
        if (!hasInstalledBase(id)) cardOnly_.push_back(id);

    std::array<NsApplicationRecord, 32> records{};
    constexpr int MaxTitles = 4096;
    for (int offset = 0; offset < MaxTitles; offset += records.size()) {
        s32 read = 0;
        result_ = nsListApplicationRecord(records.data(), records.size(), offset, &read);
        if (R_FAILED(result_)) break;
        if (read < 0 || read > static_cast<s32>(records.size())) {
            result_ = MAKERESULT(Module_Libnx, LibnxError_BadInput);
            break;
        }
        for (int index = 0; index < read; ++index) {
            const u64 id = records[index].application_id;
            if (!id) continue;
            if (std::ranges::find(knownCards_, id) != knownCards_.end()) {
                append(ids_, id);
                continue;
            }
            if (std::ranges::binary_search(catalog.forgotten, id)) {
                if (hasInstalledBase(id)) append(ids_, id);
                continue;
            }
            bool installed = false;
            // Retain the original record if this start context cannot query installation status.
            if (R_FAILED(nsIsAnyApplicationEntityInstalled(id, &installed)) ||
                (installed && !hasOnlyDependentContent(id))) append(ids_, id);
        }
        if (read < static_cast<s32>(records.size())) break;
    }
    if (R_FAILED(result_)) ids_.clear();
    for (const auto id : knownCards_) append(ids_, id);
}

void Library::rememberGameCard(const GameCardSnapshot& card) {
    if (card.state != GameCardState::Ready) return;
    for (const auto id : card.titles) rememberMountedTitle(id, buffer_);
}

Library::~Library() {
    for (auto& slot : slots_) SDL_DestroyTexture(slot.title.cover);
    if (serviceOpen_) nsExit();
}

int Library::count() const { return static_cast<int>(ids_.size()); }

Result Library::error() const { return result_; }

bool Library::requiresGameCard(u64 title) const {
    return std::ranges::find(cardOnly_, title) != cardOnly_.end();
}

u64 Library::idAt(int index) const {
    return index >= 0 && index < count() ? ids_[index] : 0;
}

int Library::indexOf(u64 id) const {
    const auto pos = std::ranges::find(ids_, id);
    return pos == ids_.end() ? -1 : static_cast<int>(pos - ids_.begin());
}

const Title* Library::cached(int index) const {
    for (const auto& slot : slots_) {
        if (slot.index == index) return &slot.title;
    }
    return nullptr;
}

void Library::updateVisible(int center, int selected) {
    if (ids_.empty()) return;
    std::array<int, 2 * flow::PrefetchRadius + 2> indices{};
    size_t size = 0;
    indices[size++] = selected;
    for (int radius = 0; radius <= flow::PrefetchRadius; ++radius) {
        if (center - radius >= 0) indices[size++] = center - radius;
        if (radius && center + radius < count()) indices[size++] = center + radius;
    }
    updateVisible(std::span{indices}.first(size));
}

void Library::updateVisible(std::span<const int> selection) {
    ++frame_;
    const auto wanted = [selection](int index) {
        return std::ranges::find(selection, index) != selection.end();
    };
    for (auto& slot : slots_)
        if (slot.index >= 0 && wanted(slot.index)) slot.used = frame_;

    const auto missing = std::ranges::find_if(selection, [&](int index) {
        return index >= 0 && index < count() && !cached(index);
    });
    if (missing == selection.end()) return;

    Slot* next = nullptr;
    for (auto& slot : slots_) {
        if (slot.index < 0) {
            next = &slot;
            break;
        }
        if (!wanted(slot.index) && (!next || slot.used < next->used)) next = &slot;
    }
    if (!next) return;

    // One decode/upload per frame, with the animated visible window pinned.
    SDL_DestroyTexture(next->title.cover);
    *next = {};
    next->used = frame_;
    load(*next, *missing);
}

namespace {
SDL_Color coverAmbient(const SDL_Surface& surface) {
    int red = 0;
    int green = 0;
    int blue = 0;
    int total = 0;
    for (int y = 1; y <= 7; ++y) {
        const auto* row = static_cast<const Uint8*>(surface.pixels) + (surface.h * y / 8) * surface.pitch;
        for (int x = 1; x <= 7; ++x) {
            const auto* pixel = row + (surface.w * x / 8) * 4;
            const int maxChannel = std::max({pixel[0], pixel[1], pixel[2]});
            const int minChannel = std::min({pixel[0], pixel[1], pixel[2]});
            // Prefer saturated samples while still giving monochrome covers a palette.
            const int weight = 18 + maxChannel - minChannel;
            red += pixel[0] * weight;
            green += pixel[1] * weight;
            blue += pixel[2] * weight;
            total += weight;
        }
    }
    return {static_cast<Uint8>(20 + red * 3 / (4 * total)),
            static_cast<Uint8>(32 + green * 3 / (4 * total)),
            static_cast<Uint8>(45 + blue * 3 / (4 * total)), 255};
}
} // namespace

void Library::load(Slot& slot, int index) {
    slot.index = index;
    auto& title = slot.title;
    title.id = ids_[index];

    const bool mounted = std::ranges::find(gameCard_.titles, title.id) != gameCard_.titles.end();
    const bool physical = requiresGameCard(title.id);
    const bool readLive = serviceOpen_ && (!physical || mounted);
    std::span<const u8> image;
    if (readLive) image = readControlData(title, buffer_);

    const bool remembered = std::ranges::find(knownCards_, title.id) != knownCards_.end();
    const auto saved = remembered ? game_card_library::read(title.id) : std::nullopt;
    if (saved) {
        if (title.name.empty()) title.name = saved->name;
        if (title.publisher.empty()) title.publisher = saved->publisher;
        if (title.version.empty()) title.version = saved->version;
        if (image.empty()) image = saved->cover;
    }
    if (title.name.empty()) {
        auto cache = application_label::name(title.id);
        title.name = std::move(cache.name);
        if (title.publisher.empty()) title.publisher = std::move(cache.publisher);
        if (physical && title.version.empty()) title.version = std::move(cache.version);
    }
    if (title.name.empty()) title.name = "Titelinformationen fehlen";

    const auto cachedIcon = image.empty() ? application_label::cover(title.id) : std::vector<u8>{};
    if (!cachedIcon.empty()) image = cachedIcon;
    if (!image.empty()) {
        SDL_RWops* jpg = SDL_RWFromConstMem(image.data(), static_cast<int>(image.size()));
        if (!jpg) return;
        SDL_Surface* decoded = IMG_Load_RW(jpg, 1);
        if (!decoded) return;
        SDL_Surface* rgba = nullptr;
        if (decoded->w > 0 && decoded->h > 0 && decoded->w <= 512 && decoded->h <= 512)
            rgba = SDL_ConvertSurfaceFormat(decoded, SDL_PIXELFORMAT_RGBA32, 0);
        SDL_FreeSurface(decoded);
        if (!rgba) return;
        title.ambient = coverAmbient(*rgba);
        title.cover = SDL_CreateTextureFromSurface(renderer_, rgba);
        SDL_FreeSurface(rgba);
        if (title.cover) SDL_SetTextureBlendMode(title.cover, SDL_BLENDMODE_BLEND);
    }
}
