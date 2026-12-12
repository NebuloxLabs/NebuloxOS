#include "expansion_stats.hpp"
#include "application_label.hpp"
#include "game_card_library.hpp"
#include <switch.h>
#include <array>
#include <memory>
#include <set>

namespace expansion {
namespace {
bool applicationId(TitleId id) {
    return id >= 0x0100000000000000ULL && id <= 0x01ffffffffffffffULL && !(id & 0xfff);
}

void appendHistory(std::vector<TitleId>& ids, bool& partial, const std::atomic<bool>& cancel) {
    s32 total{}, start{}, end{};
    if (R_FAILED(pdmqryGetAvailablePlayEventRange(&total, &start, &end)) || total < 0 || start < 0) {
        partial = true;
        return;
    }
    if (!total) return;
    std::array<PdmAppletEvent, 64> events{};
    for (int batch = 0; batch < 64 && !cancel.load(std::memory_order_relaxed); ++batch) {
        s32 count{};
        if (R_FAILED(pdmqryQueryAppletEvent(start, false, events.data(), events.size(), &count)) ||
            count < 0 || count > static_cast<s32>(events.size())) {
            partial = true;
            return;
        }
        if (!count) return;
        u32 last = static_cast<u32>(start);
        for (s32 i = 0; i < count; ++i) {
            const auto& event = events[i];
            last = std::max(last, event.entry_index);
            if (applicationId(event.program_id)) ids.push_back(event.program_id);
        }
        if (count < static_cast<s32>(events.size()) || (end >= 0 && last >= static_cast<u32>(end))) return;
        if (last >= static_cast<u32>(std::numeric_limits<s32>::max())) break;
        start = static_cast<s32>(last + 1);
    }
    partial = true;
}

PlayMetadata readMetadata(TitleId id, NsApplicationControlData* control) {
    PlayMetadata metadata;
    u64 size{};
    if (control && R_SUCCEEDED(nsGetApplicationControlData(
            NsApplicationControlSource_Storage, id, control, sizeof(*control), &size)) &&
        size >= offsetof(NsApplicationControlData, icon) && size <= sizeof(*control)) {
        NacpLanguageEntry* language{};
        if (R_SUCCEEDED(nacpGetLanguageEntry(&control->nacp, &language)) && language) {
            metadata.name.assign(language->name, strnlen(language->name, sizeof(language->name)));
            metadata.publisher.assign(language->author, strnlen(language->author, sizeof(language->author)));
        }
        const auto& version = control->nacp.display_version;
        metadata.version.assign(version, strnlen(version, sizeof(version)));
        const auto bytes = size - offsetof(NsApplicationControlData, icon);
        if (application_label::coverDimensions(control->icon, bytes))
            metadata.controlCover.assign(control->icon, control->icon + bytes);
    }
    if (auto saved = game_card_library::read(id)) {
        if (metadata.name.empty()) metadata.name = std::move(saved->name);
        if (metadata.publisher.empty()) metadata.publisher = std::move(saved->publisher);
        if (metadata.version.empty()) metadata.version = std::move(saved->version);
        metadata.cardCover = std::move(saved->cover);
    }
    const auto cached = application_label::name(id);
    if (metadata.name.empty()) metadata.name = cached.name;
    if (metadata.publisher.empty()) metadata.publisher = cached.publisher;
    if (metadata.version.empty()) metadata.version = cached.version;
    metadata.cachedCover = application_label::cover(id);
    return metadata;
}
}

Statistics readStatistics(std::vector<TitleId> ids, TitleId detail, Player player, const std::atomic<bool>& cancel) {
    Statistics out;
    Result rc = accountInitialize(AccountServiceType_System);
    if (R_SUCCEEDED(rc)) {
        std::array<AccountUid, ACC_USER_LIST_SIZE> accounts{};
        s32 count = 0;
        rc = accountListAllUsers(accounts.data(), accounts.size(), &count);
        out.accountsAvailable = R_SUCCEEDED(rc) && count >= 0 && count <= static_cast<s32>(accounts.size());
        if (out.accountsAvailable) {
            for (s32 i = 0; i < count; ++i) {
                const auto& id = accounts[i];
                if (!accountUidIsValid(&id)) continue;
                AccountProfile profile{};
                std::string name;
                if (R_SUCCEEDED(accountGetProfile(&profile, id))) {
                    AccountProfileBase info{};
                    if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &info)))
                        name.assign(info.nickname, std::find(std::begin(info.nickname), std::end(info.nickname), '\0'));
                    accountProfileClose(&profile);
                }
                out.players.push_back({id.uid[0], id.uid[1], std::move(name)});
            }
        }
        accountExit();
    }
    rc = pdmqryInitialize();
    if (R_FAILED(rc)) { out.serviceResult = rc; return out; }
    if (!detail) {
        auto catalog = game_card_library::catalog();
        ids.insert(ids.end(), catalog.remembered.begin(), catalog.remembered.end());
        appendHistory(ids, out.partial, cancel);
    }
    constexpr std::size_t MaxQueries = 1024;
    std::set<TitleId> queried;
    const AccountUid user{{player.low, player.high}};
    const bool personalized = accountUidIsValid(&user);
    for (const auto id : ids) {
        if (!applicationId(id) || !queried.insert(id).second) continue;
        if (cancel.load(std::memory_order_relaxed)) break;
        if (out.attempted == MaxQueries) { out.partial = true; break; }
        ++out.attempted;
        PdmPlayStatistics entry{};
        rc = personalized ? pdmqryQueryPlayStatisticsByApplicationIdAndUserAccountId(id, user, false, &entry) :
                            pdmqryQueryPlayStatisticsByApplicationId(id, false, &entry);
        if (R_FAILED(rc) || entry.program_id != id) {
            if (R_FAILED(rc) && !out.serviceResult) out.serviceResult = rc;
            out.partial = true;
            continue;
        }
        if (!entry.playtime && !entry.total_launches && !detail) continue;
        out.plays.push_back({id, entry.playtime, entry.total_launches,
            entry.last_timestamp_network ? entry.last_timestamp_network : entry.last_timestamp_user});
    }
    pdmqryExit();
    const bool nsReady = R_SUCCEEDED(nsInitialize());
    auto control = nsReady ? std::make_unique<NsApplicationControlData>() : nullptr;
    auto visible = out.plays;
    for (const bool recent : {false, true}) {
        rank(visible, recent);
        for (size_t i = 0; i < std::min<size_t>(10, visible.size()); ++i) {
            if (cancel.load(std::memory_order_relaxed)) break;
            const auto id = visible[i].id;
            if (!out.metadata.contains(id)) out.metadata.emplace(id, readMetadata(id, control.get()));
        }
    }
    if (nsReady) nsExit();
    return out;
}
} // namespace expansion
