#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace management {
inline std::string_view cheatBuild(std::string_view name) {
    if (name.size() != 20 || (name.substr(16) != ".txt" && name.substr(16) != ".TXT")) return {};
    const auto build = name.substr(0, 16);
    return std::all_of(build.begin(), build.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }) ? build : std::string_view{};
}

inline std::string_view cheatHeading(std::string_view line) {
    if (line.starts_with("\xef\xbb\xbf")) line.remove_prefix(3);
    constexpr auto whitespace = " \t\r";
    const auto start = line.find_first_not_of(whitespace);
    if (start == std::string_view::npos) return {};
    line = line.substr(start, line.find_last_not_of(whitespace) - start + 1);
    if (line.size() < 3) return {};
    if ((line.front() == '[' && line.back() == ']') || (line.front() == '{' && line.back() == '}')) {
        line.remove_prefix(1);
        line.remove_suffix(1);
        return line.find_first_not_of(whitespace) == std::string_view::npos ? std::string_view{} : line;
    }
    return {};
}

inline std::uint64_t little(std::span<const std::uint8_t> bytes) {
    std::uint64_t value = 0;
    for (auto i = bytes.rbegin(); i != bytes.rend(); ++i) value = (value << 8) | *i;
    return value;
}

struct LocalPatch {
    std::uint64_t id;
    std::uint32_t version;
};

inline std::optional<LocalPatch> inspectPatch(std::span<const std::uint8_t> prefix,
                                              std::uint64_t length, std::uint64_t application) {
    constexpr auto HeaderSize = 0x20;
    constexpr auto PatchHeaderSize = 0x18;
    constexpr auto DigestSize = 0x20;
    if (prefix.size() < HeaderSize + PatchHeaderSize || prefix[0xc] != 0x81 || application == 0 ||
        little(prefix.subspan(0xe, 2)) != PatchHeaderSize ||
        little(prefix.subspan(0x20, 8)) != application) return std::nullopt;
    const auto patchId = little(prefix.subspan(0, 8));
    if (patchId != (application | 0x800)) return std::nullopt;
    const auto records = little(prefix.subspan(0x10, 2));
    const auto childMeta = little(prefix.subspan(0x12, 2));
    const auto extendedData = little(prefix.subspan(0x2c, 4));
    const auto minimum = HeaderSize + PatchHeaderSize + records * 0x38 + childMeta * 0x10 +
                         extendedData + DigestSize;
    if (length != minimum) return std::nullopt;
    return LocalPatch{patchId, static_cast<std::uint32_t>(little(prefix.subspan(8, 4)))};
}

inline bool hasPackageHeader(std::string_view extension, std::span<const std::uint8_t> prefix,
                             std::uint64_t length) {
    if (extension == ".nsp" || extension == ".nsz") {
        if (prefix.size() < 16 || std::string_view(reinterpret_cast<const char*>(prefix.data()), 4) != "PFS0")
            return false;
        const auto files = little(prefix.subspan(4, 4));
        const auto strings = little(prefix.subspan(8, 4));
        return files > 0 && 16 + files * 0x18 + strings < length;
    }
    if (extension == ".xci" || extension == ".xcz") {
        return prefix.size() >= 0x104 && length > 0x200 &&
               std::string_view(reinterpret_cast<const char*>(prefix.data() + 0x100), 4) == "HEAD";
    }
    return false;
}
} // namespace management
