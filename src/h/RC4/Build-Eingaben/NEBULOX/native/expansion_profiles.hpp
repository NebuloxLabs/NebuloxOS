#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace expansion {
enum class DisplayMode { Inherit, Auto, Handheld, Dock };
struct DisplayProfile {
    int coverScale = 100;
    int reflections = 100;
    int animation = 100;
    bool contrast = false;
    bool operator==(const DisplayProfile&) const = default;
};
struct DisplayProfiles {
    DisplayMode mode = DisplayMode::Inherit;
    std::array<DisplayProfile, 2> views{{{98, 60, 70, true}, {100, 100, 100, false}}};
    bool operator==(const DisplayProfiles&) const = default;
};
inline const DisplayProfile* selectedProfile(const DisplayProfiles& config, bool docked) {
    if (config.mode == DisplayMode::Inherit) return nullptr;
    const bool useDock = config.mode == DisplayMode::Dock || (config.mode == DisplayMode::Auto && docked);
    return &config.views[useDock ? 1 : 0];
}
std::optional<DisplayProfiles> decodeProfiles(std::string_view text);
std::string encodeProfiles(const DisplayProfiles& value);
} // namespace expansion
