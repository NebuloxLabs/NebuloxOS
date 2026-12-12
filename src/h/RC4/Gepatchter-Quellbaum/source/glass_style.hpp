#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace glass {
inline constexpr int Radius = 19;
inline constexpr int Feather = 12;
inline constexpr int SkinWidth = 88;
inline constexpr int SkinHeight = 104;

struct Color {
    std::uint8_t r, g, b, a;
};

inline constexpr Color Background{0, 0, 0, 255};
inline constexpr Color Text{233, 244, 255, 255};
inline constexpr Color Muted{158, 175, 192, 255};
inline constexpr Color InactiveIcon{137, 159, 178, 255};
inline constexpr Color Accent{79, 230, 255, 255};
inline constexpr Color Divider{115, 159, 213, 39};
inline constexpr int ArcSteps = 5;

inline std::array<float, 2> cornerOffset(int corner, int point) {
    constexpr float sin[]{0, 0.38268343f, 0.70710678f, 0.92387953f, 1};
    const float a = sin[point];
    const float b = sin[ArcSteps - 1 - point];
    const float x[]{a, b, -a, -b};
    const float y[]{-b, a, b, -a};
    return {x[corner], y[corner]};
}

inline std::uint8_t byte(float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f));
}

inline float roundedDistance(float x, float y, float w, float h, float radius) {
    const float dx = std::abs(x - w / 2) - (w / 2 - radius);
    const float dy = std::abs(y - h / 2) - (h / 2 - radius);
    const float positiveX = std::max(0.0f, dx);
    const float positiveY = std::max(0.0f, dy);
    return std::sqrt(positiveX * positiveX + positiveY * positiveY) +
           std::min(0.0f, std::max(dx, dy)) - radius;
}

// One texel of a panel or its optional focus overlay. Generated only at startup.
inline Color sample(int x, int y, bool focus, bool polished = true, bool header = false) {
    constexpr int innerWidth = SkinWidth - 2 * Feather;
    constexpr int innerHeight = SkinHeight - 2 * Feather;
    const float localX = x + 0.5f - Feather;
    const float localY = y + 0.5f - Feather;
    const float distance = roundedDistance(localX, localY, innerWidth, innerHeight, Radius);
    if (!polished) {
        if (distance > 0) return {};
        return distance > -1 ? Color{56, 74, 93, 188} : Color{11, 20, 33, 218};
    }
    if (distance > 0.0f) {
        const float extent = focus ? distance : std::max(0.0f, distance - localY / 64.0f);
        const float fading = std::max(0.0f, 1.0f - extent / (Feather - 1));
        if (focus) return {60, 196, 223, byte(29 * fading * fading)};
        return {1, 4, 10, byte(76 * fading * fading)};
    }

    const float height = std::clamp(localY / innerHeight, 0.0f, 1.0f);
    const float edge = std::clamp(distance + 1.05f, 0.0f, 1.0f);
    const float sheen = std::exp(-std::max(0.0f, localY) * 0.19f);
    if (focus) {
        return {byte(19 + 26 * edge), byte(82 + 88 * edge), byte(103 + 102 * edge),
                byte(std::lerp(34, 13, height) + 14 * sheen + edge * (68 + 34 * sheen))};
    }
    if (header) {
        return {byte(std::lerp(34, 10, height) + 7 * sheen + 20 * edge),
                byte(std::lerp(84, 39, height) + 9 * sheen + 27 * edge),
                byte(std::lerp(116, 66, height) + 11 * sheen + 31 * edge),
                byte(std::lerp(246, 251, height))};
    }
    return {byte(std::lerp(21, 10, height) + 9 * sheen + 25 * edge),
            byte(std::lerp(38, 23, height) + 10 * sheen + 35 * edge),
            byte(std::lerp(59, 41, height) + 11 * sheen + 48 * edge),
            byte(std::lerp(184, 211, height))};
}

inline std::array<int, 4> panelAxis(int start, int size) {
    const int arc = std::min(Radius, std::max(0, (size - 1) / 2));
    return {start - Feather, start + arc, start + size - arc, start + size + Feather};
}

class FocusMotion {
public:
    void begin(float seconds) {
        ++frame_;
        blend_ = 1.0f - std::exp(-17.0f * std::clamp(seconds, 0.0f, 0.06f));
    }

    float amount(std::array<int, 4> bounds, bool focused) {
        Slot* candidate = nullptr;
        Slot* oldest = &slots_[0];
        for (auto& slot : slots_) {
            if (slot.seen && frame_ - slot.seen <= 2 && slot.bounds == bounds) {
                candidate = &slot;
                break;
            }
            if (slot.seen < oldest->seen) oldest = &slot;
        }
        if (!candidate) {
            if (!focused) return 0;
            candidate = oldest;
            *candidate = {bounds, 0, 0};
        }
        if (candidate->seen != frame_) {
            candidate->seen = frame_;
            candidate->value = std::lerp(candidate->value, focused ? 1.0f : 0.0f, blend_);
            if (!focused && candidate->value < 0.015f) candidate->value = 0;
        }
        return candidate->value;
    }

private:
    struct Slot {
        std::array<int, 4> bounds{};
        float value = 0;
        unsigned seen = 0;
    };
    std::array<Slot, 16> slots_{};
    unsigned frame_ = 0;
    float blend_ = 0;
};
} // namespace glass
