#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include "pyro_paths.hpp"

namespace home_update {

inline constexpr std::string_view Magic = "NEBULOX-HOME-UPDATE/1\n";
inline constexpr std::string_view ThemeMagic = "NEBULOX-HOME-UPDATE/2\n";
inline constexpr std::string_view ResourceMagic = "NEBULOX-PYRO-ASSETS/1\n";
inline constexpr std::size_t MaxHome = 16 * 1024 * 1024, MaxHeader = 4096;
inline constexpr std::size_t MaxPackage = MaxHome + 2 * pyro_assets::MaxImage + MaxHeader;
inline constexpr char Target[] = "ulaunch/bin/uMenu/main";
using Version = std::array<unsigned, 3>;
using Digest = std::array<std::uint8_t, 32>;

inline std::optional<Version> version(std::string_view value) {
    Version out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto dot = value.find('.');
        const auto field = value.substr(0, dot);
        if (field.empty() || field.size() > 5 || (field.size() > 1 && field.front() == '0')) return {};
        const auto end = field.data() + field.size();
        const auto result = std::from_chars(field.data(), end, out[i]);
        if (result.ec != std::errc{} || result.ptr != end || (dot == value.npos) != (i == 2)) return {};
        if (dot != value.npos) value.remove_prefix(dot + 1);
    }
    return out;
}

inline bool newer(std::string_view candidate, std::string_view installed) {
    const auto a = version(candidate), b = version(installed);
    return a && b && *a > *b;
}

inline std::optional<Digest> parseDigest(std::string_view hex) {
    Digest value{};
    if (hex.size() != value.size() * 2) return {};
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto field = hex.substr(i * 2, 2);
        if (field.find_first_not_of("0123456789abcdef") != field.npos) return {};
        const auto result = std::from_chars(field.data(), field.data() + 2, value[i], 16);
        if (result.ec != std::errc{} || result.ptr != field.data() + 2) return {};
    }
    return value;
}

struct FileDigest {
    std::size_t size;
    Digest digest;
    bool operator==(const FileDigest&) const = default;
};

struct ThemeResources {
    FileDigest wallpaper, preview;
    bool operator==(const ThemeResources&) const = default;
};

struct Offer {
    std::string target, base, date, notes;
    std::size_t size = 0;
    Digest payload{}, npdm{}, romfs{};
    std::optional<ThemeResources> pyro{};
    std::size_t totalSize() const { return size + (pyro ? pyro->wallpaper.size + pyro->preview.size : 0); }
    bool operator==(const Offer&) const = default;
};

inline std::optional<std::size_t> parseSize(std::string_view input, std::size_t min, std::size_t max) {
    if (input.empty()) return {};
    std::size_t size = 0;
    const auto end = input.data() + input.size();
    const auto result = std::from_chars(input.data(), end, size);
    if (result.ec != std::errc{} || result.ptr != end || size < min || size > max) return {};
    return size;
}

inline bool jpeg(std::span<const std::uint8_t> bytes) {
    return bytes.size() >= 4 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff &&
           bytes[bytes.size() - 2] == 0xff && bytes.back() == 0xd9;
}

inline std::optional<Offer> metadata(std::string_view text, bool includePyro = false, bool resourcesOnly = false) {
    const auto line = [&](std::string_view prefix) -> std::string_view {
        const auto end = text.find('\n');
        if (!text.starts_with(prefix) || end == text.npos || end <= prefix.size()) return {};
        const auto value = text.substr(prefix.size(), end - prefix.size());
        text.remove_prefix(end + 1);
        return value;
    };
    const auto target = line("version="), base = line("base="), date = line("date=");
    const auto size = resourcesOnly ? std::optional<std::size_t>{0} : parseSize(line("size="), 4, MaxHome);
    const auto payload = resourcesOnly ? std::optional<Digest>{Digest{}} : parseDigest(line("sha256="));
    const auto npdm = parseDigest(line("npdm="));
    const auto romfs = parseDigest(line("romfs="));
    std::optional<ThemeResources> pyro;
    if (includePyro || resourcesOnly) {
        const auto wallpaperSize = parseSize(line("pyro_wallpaper_size="), 4, pyro_assets::MaxImage);
        const auto wallpaperSha = parseDigest(line("pyro_wallpaper_sha256="));
        const auto previewSize = parseSize(line("pyro_preview_size="), 4, pyro_assets::MaxImage);
        const auto previewSha = parseDigest(line("pyro_preview_sha256="));
        if (!wallpaperSize || !wallpaperSha || !previewSize || !previewSha) return {};
        pyro = ThemeResources{{*wallpaperSize, *wallpaperSha}, {*previewSize, *previewSha}};
    }
    if (!newer(target, base) || !payload || !npdm || !romfs || !size || date.size() != 10 ||
        date[4] != '-' || date[7] != '-' || !text.starts_with('\n')) return {};
    for (std::size_t i = 0; i < date.size(); ++i)
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) return {};
    const int month = (date[5] - '0') * 10 + date[6] - '0';
    const int day = (date[8] - '0') * 10 + date[9] - '0';
    if (month < 1 || month > 12 || day < 1 || day > 31) return {};
    text.remove_prefix(1);
    if (text.empty() || text.size() > 2048) return {};
    for (const unsigned char c : text)
        if ((c < 32 && c != '\n') || c == 127) return {};
    return Offer{std::string(target), std::string(base), std::string(date), std::string(text), *size, *payload, *npdm, *romfs, pyro};
}

struct Parts {
    std::string_view magic, manifest;
    std::span<const std::uint8_t> signature, payload;
};

inline std::optional<Parts> split(std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) return {};
    const std::string_view view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    const auto magic = view.starts_with(ResourceMagic) ? ResourceMagic :
        (view.starts_with(ThemeMagic) ? ThemeMagic : Magic);
    if (!view.starts_with(magic) || view.size() < magic.size() + 6) return {};
    const auto sizes = bytes.subspan(magic.size(), 6);
    const auto len = std::uint32_t(sizes[0]) | std::uint32_t(sizes[1]) << 8 |
                     std::uint32_t(sizes[2]) << 16 | std::uint32_t(sizes[3]) << 24;
    const auto sig = std::size_t(sizes[4]) | std::size_t(sizes[5]) << 8;
    const auto start = magic.size() + sizes.size();
    if (len == 0 || len > 3000 || sig < 8 || sig > 80 || start + len + sig > bytes.size()) return {};
    return Parts{magic, view.substr(start, len), bytes.subspan(start + len, sig), bytes.subspan(start + len + sig)};
}

} // namespace home_update
