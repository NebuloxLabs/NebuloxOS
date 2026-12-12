#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cover_touch {

struct End {
    enum class Kind { Tap, Drag, Cancel } kind;
    float position = 0, velocity = 0;
    int target = 0;
};

class Gesture {
public:
    void begin(float x, float y, float position, float pixelsPerCover, std::uint32_t time) {
        *this = {};
        startX_ = lastX_ = x;
        startY_ = y;
        lastTime_ = time;
        pixelsPerCover_ = std::max(pixelsPerCover, 1.0f);
        origin_ = position_ = position;
    }

    bool move(float x, float y, int count, std::uint32_t time) {
        if (phase_ == Phase::Ignored) return false;
        const float dx = x - startX_, dy = y - startY_;
        if (phase_ == Phase::Tap && std::max(std::abs(dx), std::abs(dy)) >= 15.0f) {
            if (std::abs(dx) < 1.2f * std::abs(dy)) {
                phase_ = Phase::Ignored;
                return false;
            }
            phase_ = Phase::Drag;
        }
        if (phase_ != Phase::Drag) return false;

        const auto elapsed = time - lastTime_;
        if (elapsed && x != lastX_) {
            const float speed = -(x - lastX_) * 1000.0f / (pixelsPerCover_ * elapsed);
            const float previous = elapsed < 90 ? velocity_ : 0.0f;
            velocity_ = std::clamp(previous * 0.35f + speed * 0.65f, -10.0f, 10.0f);
            lastX_ = x;
            lastTime_ = time;
        }
        position_ = std::clamp(origin_ - dx / pixelsPerCover_, 0.0f, last(count));
        return true;
    }

    End finish(float x, float y, int count, std::uint32_t time) {
        if (!move(x, y, count, time))
            return {phase_ == Phase::Tap ? End::Kind::Tap : End::Kind::Cancel};
        const auto elapsed = time - lastTime_;
        const float glide = velocity_ * std::max(0.0f, 1.0f - elapsed / 90.0f);
        const float projected = std::clamp(position_ + glide * 0.15f, 0.0f, last(count));
        return {End::Kind::Drag, position_, glide, static_cast<int>(std::lround(projected))};
    }

    bool dragging() const { return phase_ == Phase::Drag; }
    float position() const { return position_; }
    int nearest() const { return static_cast<int>(std::lround(position_)); }

private:
    enum class Phase { Tap, Drag, Ignored };
    static float last(int count) { return static_cast<float>(std::max(0, count - 1)); }

    Phase phase_ = Phase::Tap;
    float startX_ = 0, startY_ = 0, lastX_ = 0, origin_ = 0, position_ = 0, velocity_ = 0;
    float pixelsPerCover_ = 180.0f;
    std::uint32_t lastTime_ = 0;
};

} // namespace cover_touch
