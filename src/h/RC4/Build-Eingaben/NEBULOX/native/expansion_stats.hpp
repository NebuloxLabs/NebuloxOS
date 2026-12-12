#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace expansion {
using TitleId = std::uint64_t;
struct Play {
    TitleId id{};
    std::uint64_t nanoseconds{}, launches{}, last{};
};
struct Player {
    std::uint64_t low{}, high{};
    std::string name;
};
struct PlayMetadata {
    std::string name, publisher, version;
    std::vector<std::uint8_t> controlCover, cardCover, cachedCover;
};
struct Statistics {
    std::vector<Player> players;
    std::vector<Play> plays;
    std::map<TitleId, PlayMetadata> metadata;
    std::uint32_t serviceResult{};
    std::size_t attempted{};
    bool accountsAvailable{}, partial{};
};
inline std::uint64_t totalPlay(const std::vector<Play>& plays) {
    std::uint64_t total = 0;
    for (const auto& play : plays) {
        if (play.nanoseconds > std::numeric_limits<std::uint64_t>::max() - total)
            return std::numeric_limits<std::uint64_t>::max();
        total += play.nanoseconds;
    }
    return total;
}
inline void rank(std::vector<Play>& plays, bool recent) {
    std::ranges::sort(plays, [recent](const Play& a, const Play& b) {
        const auto left = recent ? a.last : a.nanoseconds;
        const auto right = recent ? b.last : b.nanoseconds;
        return left == right ? a.id < b.id : left > right;
    });
}
Statistics readStatistics(std::vector<TitleId> ids, TitleId detail, Player player, const std::atomic<bool>& cancel);
}
