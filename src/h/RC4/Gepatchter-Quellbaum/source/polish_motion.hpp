#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace polish {
inline float ease(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

struct Light {
    float phase = 1;
    float opacity = 0;
};

class OneShot {
public:
    Light update(float seconds, float duration, bool start, bool enabled) {
        if (!enabled) phase_ = 1;
        else if (start) phase_ = 0;
        else phase_ = std::min(1.0f, phase_ + std::max(0.0f, seconds) / duration);
        return {phase_, ease(phase_ * 5) * ease((1 - phase_) * 3)};
    }

private:
    float phase_ = 1;
};

struct MenuFocus {
    int page, overlay, row, column, action, parameter;
    bool operator==(const MenuFocus&) const = default;
};

class MenuSweep {
public:
    Light update(std::optional<MenuFocus> focus, float seconds, bool enabled) {
        const bool changed = focus != previous_;
        previous_ = enabled ? focus : std::nullopt;
        return animation_.update(seconds, .48f, changed, enabled && focus.has_value());
    }

private:
    OneShot animation_;
    std::optional<MenuFocus> previous_;
};

class SelectionLights {
public:
    void update(std::uint64_t title, bool focused, float seconds, bool sweepOn, bool pulseOn,
                float sweepSeconds = 0.78f) {
        const bool changed = title && previous_ && title != previous_;
        sweep = sweep_.update(seconds, sweepSeconds, changed || !focused_, sweepOn && focused && title && previous_);
        pulse = pulse_.update(seconds, 0.64f, changed, pulseOn && title);
        previous_ = title;
        focused_ = focused;
    }

    Light sweep, pulse;

private:
    std::uint64_t previous_ = 0;
    bool focused_ = false;
    OneShot sweep_, pulse_;
};

inline float intensity(int level) {
    constexpr float values[]{0.55f, 0.78f, 1.0f};
    return values[std::clamp(level, 0, 2)];
}

inline int marqueeOffset(int overflow, float seconds) {
    if (overflow <= 0) return 0;
    constexpr float Pause = 0.85f;
    const float travel = std::max(0.7f, overflow / 62.0f);
    const float cycle = std::fmod(std::max(0.0f, seconds), 2 * (Pause + travel));
    const float mirrored = std::min(cycle, 2 * (Pause + travel) - cycle);
    return static_cast<int>(std::lround(overflow * ease((mirrored - Pause / 2) / travel)));
}
} // namespace polish
