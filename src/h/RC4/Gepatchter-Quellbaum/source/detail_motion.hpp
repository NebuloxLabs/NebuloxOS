#pragma once

#include <algorithm>

namespace flow {
struct DetailPose {
    float lift;
    float dock;
    float panel;
    float remainingCases;
};

inline float smooth(float progress) {
    const float t = std::clamp(progress, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

class DetailMotion {
public:
    void open() { opening_ = true; }
    void close() { opening_ = false; }
    void reset() { progress_ = 0; opening_ = false; }
    bool ready() const { return opening_ && progress_ == 1; }
    bool closed() const { return !opening_ && progress_ == 0; }

    void advance(float seconds) {
        const float delta = std::clamp(seconds, 0.0f, 0.066f) / 0.66f;
        progress_ = std::clamp(progress_ + (opening_ ? delta : -delta), 0.0f, 1.0f);
    }

    DetailPose pose() const {
        return {smooth(progress_ / 0.53f), smooth((progress_ - 0.24f) / 0.76f),
                smooth((progress_ - 0.46f) / 0.54f), 1.0f - smooth(progress_ / 0.70f)};
    }

private:
    float progress_ = 0;
    bool opening_ = false;
};
} // namespace flow
