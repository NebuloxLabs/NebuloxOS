#pragma once

#include <cstdint>

namespace native_home {

enum class HomeEntry { Startup, GameReturn, AppletReturn };

// MainMenu can also be the no-application recovery entry. Only a verified
// handoff from this boot is evidence of a Homebrew return.
constexpr HomeEntry homeEntry(std::uint32_t mode, std::uint64_t suspendedTitle, bool handoff = false) {
    if (mode != 3) return HomeEntry::Startup;
    if (suspendedTitle) return HomeEntry::GameReturn;
    return handoff ? HomeEntry::AppletReturn : HomeEntry::Startup;
}

constexpr bool needsAppletForeground(std::uint32_t mode, std::uint64_t suspendedTitle) {
    return mode == 3 && !suspendedTitle;
}

} // namespace native_home
