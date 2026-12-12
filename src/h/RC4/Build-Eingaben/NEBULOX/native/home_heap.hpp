#pragma once

#include <cstddef>
#include <cstdint>

namespace native_home {

inline constexpr std::uint64_t MiB = 1024 * 1024;
inline constexpr std::size_t RendererHeap = 224 * MiB;
inline constexpr std::size_t MinimumRendererHeap = 192 * MiB;
inline constexpr std::size_t DiagnosticHeap = 96 * MiB;

constexpr std::size_t planHeap(std::uint64_t total, std::uint64_t used) {
    constexpr auto reserve = 32 * MiB;
    constexpr auto alignment = 2 * MiB;
    if (used >= total || total - used <= reserve) return 0;
    const auto aligned = (total - used - reserve) & ~(alignment - 1);
    return aligned >= RendererHeap ? RendererHeap : static_cast<std::size_t>(aligned);
}

// Observed on the V1 HOME applet, with the already allocated 96 MiB excluded.
static_assert(planHeap(433782784, 111165440 - DiagnosticHeap) == RendererHeap);
static_assert(planHeap(260 * MiB, 23 * MiB) == 204 * MiB);
static_assert(planHeap(256 * MiB, 64 * MiB) < MinimumRendererHeap);
static_assert(planHeap(64 * MiB, 64 * MiB) == 0);

} // namespace native_home
