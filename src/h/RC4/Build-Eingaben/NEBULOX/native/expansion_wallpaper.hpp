#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace expansion {
inline constexpr size_t WallpaperLimit = 8 * 1024 * 1024;
inline constexpr std::string_view DefaultWallpaper = "NBX-WALLPAPER-DEFAULT/1\n";
struct Wallpaper {
    std::string image;
    int theme = -1;
    bool selectTheme = false;
};
bool supportedImage(std::string_view image);
std::optional<Wallpaper> parseWallpaper(std::string bytes);
bool wallpaperCandidate(std::string_view filename);
} // namespace expansion
