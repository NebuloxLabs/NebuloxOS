#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace network_settings {

struct WifiGroup {
    std::string_view ssid;
    std::optional<bool> secured;
    std::optional<std::size_t> profile;
    std::optional<std::size_t> strongestPoint;
};

// Group display rows only. The caller retains every individual scan record.
template<class Profile, class AccessPoint>
std::vector<WifiGroup> wifiGroups(std::span<const Profile> profiles, std::span<const AccessPoint> points) {
    std::vector<WifiGroup> groups;
    const auto securityKey = [&](std::string_view ssid, std::optional<bool> secured) {
        if (ssid.empty() || secured.has_value()) return secured;
        unsigned known = 0;
        const auto inspect = [&](const auto& entry) {
            if (entry.ssid == ssid && entry.secured.has_value()) known |= *entry.secured ? 2 : 1;
        };
        std::ranges::for_each(profiles, inspect);
        std::ranges::for_each(points, inspect);
        // Unknown security may join a single known kind, never bridge open and protected rows.
        return known == 1 || known == 2 ? std::optional(known == 2) : std::nullopt;
    };
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const auto& profile = profiles[i];
        const auto key = securityKey(profile.ssid, profile.secured);
        const auto group = std::ranges::find_if(groups, [&](const WifiGroup& row) {
            return !profile.ssid.empty() && row.ssid == profile.ssid && row.secured == key &&
                profiles[*row.profile].securityProfile == profile.securityProfile;
        });
        if (group == groups.end()) groups.push_back({profile.ssid, key, i, {}});
        else if (profile.connected && !profiles[*group->profile].connected) group->profile = i;
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& point = points[i];
        const auto key = securityKey(point.ssid, point.secured);
        WifiGroup* candidate = nullptr;
        WifiGroup* scanGroup = nullptr;
        std::size_t matchingProfiles = 0;
        for (auto& row : groups) {
            if (point.ssid.empty() || row.ssid != point.ssid || row.secured != key) continue;
            if (row.profile) {
                ++matchingProfiles;
                candidate = &row;
            } else {
                scanGroup = &row;
            }
        }
        // Without matching authentication data a scan cannot identify one of several saved profiles.
        auto* row = matchingProfiles == 1 ? candidate : scanGroup;
        if (!row) groups.push_back({point.ssid, key, {}, i});
        else if (!row->strongestPoint || point.strength > points[*row->strongestPoint].strength) row->strongestPoint = i;
    }
    return groups;
}

} // namespace network_settings
