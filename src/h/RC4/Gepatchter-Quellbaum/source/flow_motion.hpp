#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace flow {
inline constexpr float CenterX = 640.0f;
inline constexpr float CenterY = 331.0f;
inline constexpr float FloorY = 503.0f;
inline constexpr float FocalLength = 875.0f;
inline constexpr int VisibleRadius = 3;
inline constexpr int PrefetchRadius = VisibleRadius + 1;
inline constexpr float FullRange = 2.85f;
inline constexpr float ReducedRange = 2.40f;

// A short exponential ease-out keeps motion continuous when the target changes.
inline float advance(float position, int selected, float seconds) {
    const float distance = static_cast<float>(selected) - position;
    if (std::abs(distance) < 0.002f) return static_cast<float>(selected);
    return position + distance * -std::expm1(-14.0f * std::clamp(seconds, 0.0f, 0.1f));
}

struct Point {
    float x;
    float y;
};

using Quad = std::array<Point, 4>;

struct Camera {
    float centerX = CenterX, centerY = CenterY, floorY = FloorY, lens = FocalLength;
    float spread = 146, gap = 84, depth = 158, angle = .79f, zoom = 1, rise = 0;
};

class CasePose {
public:
    explicit CasePose(float offset, float lift = 0, float dock = 0, float slide = 0)
        : x_(std::lerp(offset * 146.0f + 84.0f * std::tanh(2.2f * offset), -412.0f, dock) + slide),
          depth_(158.0f * std::abs(offset) * (1.0f - lift)),
          centerY_(CenterY - 16.0f * dock),
          zoom_(1.0f + 0.28f * lift + 0.13f * dock) {
        const float angle = -0.79f * std::tanh(2.0f * offset) * (1.0f - lift);
        sine_ = std::sin(angle);
        cosine_ = std::cos(angle);
    }

    CasePose(const Camera& camera, float offset, float lift = 0, float dock = 0, float slide = 0)
        : x_(std::lerp(camera.centerX - CenterX + offset * camera.spread + camera.gap * std::tanh(2.2f * offset),
                       -412.0f, dock) + slide),
          depth_(camera.depth * std::abs(offset) * (1.0f - lift)),
          centerY_(std::lerp(camera.centerY - camera.rise * (1 - std::exp(-std::abs(offset))), CenterY - 16, dock)),
          zoom_(std::lerp(camera.zoom, 1.0f, dock) + 0.28f * lift + 0.13f * dock),
          focalLength_(std::lerp(camera.lens, FocalLength, dock)), floorY_(camera.floorY) {
        const float angle = -camera.angle * std::tanh(2.0f * offset) * (1.0f - lift);
        sine_ = std::sin(angle);
        cosine_ = std::cos(angle);
    }

    void scale(float factor) { zoom_ *= factor; }
    float floor() const { return floorY_; }

    Point project(float x, float y, float z) const {
        const float depth = depth_ - x * sine_ + z * cosine_;
        const float scale = zoom_ * focalLength_ / (focalLength_ + depth);
        return {CenterX + x_ + (x * cosine_ + z * sine_) * scale,
                centerY_ + (y + depth_ * 0.035f) * scale};
    }

    Quad face(float x1, float y1, float x2, float y2, float z) const {
        return {project(x1, y1, z), project(x2, y1, z),
                project(x2, y2, z), project(x1, y2, z)};
    }

    bool leftSpineFacesCamera() const { return sine_ < 0.0f; }

private:
    float x_;
    float depth_;
    float centerY_;
    float zoom_;
    float sine_;
    float cosine_;
    float focalLength_ = FocalLength;
    float floorY_ = FloorY;
};

inline bool contains(const Quad& quad, Point point) {
    bool positive = false;
    bool negative = false;
    for (size_t i = 0; i < quad.size(); ++i) {
        const auto a = quad[i];
        const auto b = quad[(i + 1) % quad.size()];
        const float cross = (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
        positive |= cross > 0;
        negative |= cross < 0;
    }
    return (positive || negative) && !(positive && negative);
}

template <typename Draw>
void forVisible(float position, int count, float range, Draw draw) {
    const int center = static_cast<int>(std::lround(position));
    int left = std::max(0, center - VisibleRadius);
    int right = std::min(count - 1, center + VisibleRadius);
    while (left <= right) {
        const int next = std::abs(left - position) >= std::abs(right - position) ? left++ : right--;
        const float offset = next - position;
        if (std::abs(offset) < range) draw(next, offset);
    }
}

class DirectionRepeat {
public:
    int update(int direction, std::uint32_t now) {
        if (direction == 0) {
            reset();
            return 0;
        }
        if (direction != held_) {
            held_ = direction;
            last_ = now;
            delay_ = 320;
            return direction;
        }
        if (now - last_ < delay_) return 0;
        last_ = now;
        delay_ = 100;
        return direction;
    }

    void reset() { held_ = 0; }

private:
    int held_ = 0;
    std::uint32_t last_ = 0;
    std::uint32_t delay_ = 0;
};

class FrameBudget {
public:
    void observe(float seconds) {
        // Ignore suspend and debugger pauses. Isolated slow frames do not change quality.
        if (seconds <= 0.0f || seconds > 0.12f) return;
        average_ += (seconds - average_) * std::min(seconds * 4.0f, 1.0f);
        const bool switchQuality = reduced_ ? average_ < 0.0178f : average_ > 0.0205f;
        sustained_ = switchQuality ? sustained_ + seconds : 0.0f;
        if (sustained_ >= (reduced_ ? 3.0f : 0.65f)) {
            reduced_ = !reduced_;
            sustained_ = 0.0f;
        }
    }

    bool reduced() const { return reduced_; }

private:
    float average_ = 1.0f / 60.0f;
    float sustained_ = 0.0f;
    bool reduced_ = false;
};
} // namespace flow
