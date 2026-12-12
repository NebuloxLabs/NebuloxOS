#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include "management_format.hpp"

namespace premium {
struct AssetRanges {
    std::uint64_t iconOffset;
    std::uint64_t iconSize;
    std::uint64_t nacpOffset;
    std::uint64_t nacpSize;
};

inline bool magic(std::span<const std::uint8_t> at, const char* name) {
    return at.size() >= 4 && at[0] == name[0] && at[1] == name[1] && at[2] == name[2] && at[3] == name[3];
}

inline std::optional<AssetRanges> appAssets(std::span<const std::uint8_t> asset,
                                             std::uint64_t start, std::uint64_t length) {
    if (asset.size() < 56 || !magic(asset, "ASET") || start > length ||
        length - start < 56 || management::little(asset.subspan(4, 4)) != 0) return std::nullopt;
    const auto limit = length - start;
    const auto range = [=](size_t at, std::uint64_t max) {
        const auto offset = management::little(asset.subspan(at, 8));
        const auto size = management::little(asset.subspan(at + 8, 8));
        return offset >= 56 && offset <= limit && size > 0 && size <= max && size <= limit - offset
            ? std::array<std::uint64_t, 2>{start + offset, size} : std::array<std::uint64_t, 2>{0, 0};
    };
    const auto icon = range(8, 512 * 1024);
    const auto nacp = range(24, 0x4000);
    return AssetRanges{icon[0], icon[1], nacp[0], nacp[1]};
}

inline std::optional<std::uint64_t> nroEnd(std::span<const std::uint8_t> header, std::uint64_t length) {
    if (header.size() < 32 || !magic(header.subspan(16), "NRO0")) return std::nullopt;
    const auto end = management::little(header.subspan(24, 4));
    return end >= 0x80 && end <= length ? std::optional<std::uint64_t>(end) : std::nullopt;
}
} // namespace premium
