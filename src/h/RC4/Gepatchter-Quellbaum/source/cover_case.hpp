#pragma once

#include "flow_motion.hpp"

namespace home_case {
inline constexpr float HalfWidth = 111;
inline constexpr float HalfHeight = 146;
inline constexpr float Radius = 6;
inline constexpr float Front = -12;
inline constexpr float PrintRim = 4;

// Critically damped motion, integrated analytically so a new input retains velocity.
class Slide {
public:
    void advance(int selected, int count, float seconds) {
        const auto last = static_cast<float>(std::max(0, count - 1));
        const auto target = std::clamp(static_cast<float>(selected), 0.0f, last);
        const float dt = std::clamp(seconds, 0.0f, 0.1f);
        const float distance = position_ - target;
        constexpr float Response = 23.0f;
        const float tangent = velocity_ + Response * distance;
        const float decay = std::exp(-Response * dt);
        const float next = target + (distance + tangent * dt) * decay;
        velocity_ = (velocity_ - Response * tangent * dt) * decay;
        position_ = std::clamp(next, 0.0f, last);
        if (position_ != next) velocity_ = 0;
        if (std::abs(position_ - target) < 0.002f && std::abs(velocity_) < 0.035f) {
            position_ = target;
            velocity_ = 0;
        }
    }
    void place(float position, float velocity, int count) {
        position_ = std::clamp(position, 0.0f, static_cast<float>(std::max(0, count - 1)));
        velocity_ = velocity;
    }

    float position() const { return position_; }
    float velocity() const { return velocity_; }

private:
    float position_ = 0;
    float velocity_ = 0;
};

struct Print {
    float halfWidth;
    float top;
    float bottom;
};

inline Print fitPrint(int width, int height) {
    constexpr float AreaWidth = 2 * (HalfWidth - PrintRim);
    constexpr float AreaHeight = 2 * (HalfHeight - PrintRim);
    const float scale = std::min(AreaWidth / std::max(1, width), AreaHeight / std::max(1, height));
    const float halfWidth = std::max(1, width) * scale / 2;
    const float halfHeight = std::max(1, height) * scale / 2;
    return {halfWidth, -halfHeight, halfHeight};
}
} // namespace home_case