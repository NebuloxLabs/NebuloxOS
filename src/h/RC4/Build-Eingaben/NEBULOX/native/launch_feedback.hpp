#pragma once

#include <cstdint>

namespace launch_feedback {

// This is evidence of a queued request, not of a specific launch error.
struct Pending {
    std::uint64_t title;
    std::uint64_t timeNs;
};

constexpr bool unconfirmed(Pending pending, std::uint64_t nowNs, std::uint64_t suspendedTitle) {
    return pending.title != 0 && pending.timeNs != 0 && suspendedTitle == 0 &&
           nowNs >= pending.timeNs && nowNs - pending.timeNs <= 90'000'000'000ULL;
}

void remember(std::uint64_t title);
std::uint64_t takeUnconfirmed(std::uint64_t suspendedTitle);

} // namespace launch_feedback
