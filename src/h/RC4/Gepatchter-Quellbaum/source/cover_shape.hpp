#pragma once

#include "flow_motion.hpp"
#include "glass_style.hpp"

namespace cover {
inline constexpr float ArtHalf = 116;
inline constexpr float ArtY = -17;
inline constexpr float ArtTop = ArtY - ArtHalf;
inline constexpr float ArtBottom = ArtY + ArtHalf;

using Outline = std::array<flow::Point, 4 * glass::ArcSteps>;

inline Outline outline(float halfW, float halfH, float y, float radius) {
    Outline points{};
    for (int corner = 0; corner < 4; ++corner) {
        const float cx = (corner < 2 ? 1 : -1) * (halfW - radius);
        const float cy = y + ((corner == 1 || corner == 2) ? 1 : -1) * (halfH - radius);
        for (int step = 0; step < glass::ArcSteps; ++step) {
            const auto [dx, dy] = glass::cornerOffset(corner, step);
            points[corner * glass::ArcSteps + step] = {cx + radius * dx, cy + radius * dy};
        }
    }
    return points;
}

struct Slices {
    static constexpr int Capacity = 2 * glass::ArcSteps + 7;
    struct Slice { float x, inset; };
    std::array<Slice, Capacity> values{};
    int count = 0;
};

inline Slices slices(float radius, bool reduced) {
    Slices result;
    const int sections = reduced ? 3 : 8;
    const auto add = [&](float x, float inset) { result.values[result.count++] = {x, inset}; };
    if (radius > 0) {
        for (int step = 0; step < glass::ArcSteps; ++step) {
            const auto [dx, dy] = glass::cornerOffset(3, step);
            add(-ArtHalf + radius * (1 + dx), radius * (1 + dy));
        }
        for (int i = 1; i < sections; ++i)
            add(std::lerp(-ArtHalf + radius, ArtHalf - radius, static_cast<float>(i) / sections), 0);
        for (int step = 0; step < glass::ArcSteps; ++step) {
            const auto [dx, dy] = glass::cornerOffset(0, step);
            add(ArtHalf + radius * (dx - 1), radius * (1 + dy));
        }
    } else {
        for (int i = 0; i <= sections; ++i)
            add(std::lerp(-ArtHalf, ArtHalf, static_cast<float>(i) / sections), 0);
    }
    return result;
}

// The diagonal is measured in cover coordinates before perspective projection.
inline float diagonal(flow::Point p) { return p.x + 0.48f * (p.y - ArtY); }

struct Polygon {
    std::array<flow::Point, Outline{}.size() + 4> points{};
    int count = 0;
};

inline Polygon clip(const Polygon& input, float boundary, bool keepHigher) {
    Polygon output;
    if (!input.count) return output;
    auto previous = input.points[input.count - 1];
    float before = diagonal(previous) - boundary;
    for (int i = 0; i < input.count; ++i) {
        const auto current = input.points[i];
        const float after = diagonal(current) - boundary;
        const bool wasInside = keepHigher ? before >= 0 : before <= 0;
        const bool isInside = keepHigher ? after >= 0 : after <= 0;
        if (wasInside != isInside) {
            const float t = before / (before - after);
            output.points[output.count++] = {std::lerp(previous.x, current.x, t),
                                             std::lerp(previous.y, current.y, t)};
        }
        if (isInside) output.points[output.count++] = current;
        previous = current;
        before = after;
    }
    return output;
}

inline Polygon band(const Outline& source, float from, float to) {
    Polygon polygon;
    std::copy(source.begin(), source.end(), polygon.points.begin());
    polygon.count = source.size();
    return clip(clip(polygon, from, true), to, false);
}
} // namespace cover
