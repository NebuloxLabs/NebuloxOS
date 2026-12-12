#include "expansion_wallpaper.hpp"
#include "application_label.hpp"
#include <algorithm>
#include <array>

namespace expansion {
namespace {
constexpr std::array<std::string_view, 5> Slugs{"blue", "eclipse", "aurora", "crimson", "galaxy"};
constexpr std::string_view WallpaperMagic = "NBX-WALLPAPER/1 ";
constexpr std::string_view ThemeMagic = "NBX-THEME-PACK/1 ";
}
bool supportedImage(std::string_view image) {
    if (image.size() > WallpaperLimit) return false;
    const auto* raw = reinterpret_cast<const std::uint8_t*>(image.data());
    if (image.starts_with("\x89PNG\r\n\x1a\n")) {
        if (image.size() < 33 || image.substr(8, 8) != std::string_view("\0\0\0\rIHDR", 8)) return false;
        const auto number = [raw](int at) {
            return (std::uint32_t(raw[at]) << 24) | (std::uint32_t(raw[at + 1]) << 16) |
                   (std::uint32_t(raw[at + 2]) << 8) | raw[at + 3];
        };
        const auto w = number(16), h = number(20);
        return w && h && w <= 2048 && h <= 2048;
    }
    return application_label::coverDimensions(raw, image.size(), 2048);
}
std::optional<Wallpaper> parseWallpaper(std::string bytes) {
    if (bytes.size() > WallpaperLimit + 64) return std::nullopt;
    const bool theme = bytes.starts_with(ThemeMagic);
    const bool pack = theme || bytes.starts_with(WallpaperMagic);
    if (!pack) {
        if (!supportedImage(bytes)) return std::nullopt;
        return Wallpaper{std::move(bytes), -1, false};
    }
    const auto end = bytes.find('\n');
    const auto header = theme ? ThemeMagic : WallpaperMagic;
    if (end == bytes.npos || end > 64) return std::nullopt;
    const auto slug = std::string_view(bytes).substr(header.size(), end - header.size());
    const auto selected = std::ranges::find(Slugs, slug);
    if (selected == Slugs.end()) return std::nullopt;
    bytes.erase(0, end + 1);
    if ((!theme || !bytes.empty()) && !supportedImage(bytes)) return std::nullopt;
    return Wallpaper{std::move(bytes), static_cast<int>(selected - Slugs.begin()), theme};
}
bool wallpaperCandidate(std::string_view filename) {
    const auto dot = filename.rfind('.');
    if (dot == filename.npos || filename.size() - dot > 7) return false;
    std::string extension(filename.substr(dot));
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : static_cast<char>(c);
    });
    return extension == ".jpg" || extension == ".jpeg" || extension == ".png" ||
           extension == ".nbxwp" || extension == ".nbxth";
}
} // namespace expansion
