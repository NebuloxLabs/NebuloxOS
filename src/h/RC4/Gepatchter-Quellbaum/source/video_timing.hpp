#pragma once

#include <algorithm>
#include <cstdint>
#include <numeric>

namespace video {
inline constexpr unsigned TargetFps = 25;
inline constexpr unsigned FallbackFps = 15;

struct FrameRate {
    std::uint32_t rate = TargetFps;
    std::uint32_t scale = 1;
    double fps() const { return static_cast<double>(rate) / scale; }
};

// AVI uses one stream time base. Derive it from the span of real encoded frames.
inline FrameRate measuredRate(unsigned frames, std::uint32_t firstMs, std::uint32_t lastMs) {
    if (frames < 2 || lastMs <= firstMs) return {};
    const std::uint32_t numerator = 1000 * (frames - 1);
    const std::uint32_t denominator = lastMs - firstMs;
    const auto divisor = std::gcd(numerator, denominator);
    return {numerator / divisor, denominator / divisor};
}

struct Timing {
    std::uint64_t totalUs = 0;
    std::uint32_t peakUs = 0;
    unsigned samples = 0;

    void add(std::uint32_t timeUs) {
        totalUs += timeUs;
        peakUs = std::max(peakUs, timeUs);
        ++samples;
    }
    double averageMs() const { return samples ? static_cast<double>(totalUs) / samples / 1000.0 : 0; }
};

class CaptureCadence {
public:
    // The returned count is the number of earlier slots missed since the last attempt.
    // A single render pass can always deliver at most one new image.
    int due(std::uint32_t elapsedMs) {
        const int slot = static_cast<int>((elapsedMs - anchorMs_) * fps_ / 1000);
        if (slot <= lastSlot_) return -1;
        const int missed = slot - lastSlot_ - 1;
        lastSlot_ = slot;
        return missed;
    }

    void observeRender(float seconds) {
        ++renders_;
        if (seconds > .022f) ++slowRenders_;
    }

    unsigned observeAttempt(std::uint32_t elapsedMs, unsigned missed, bool captured, std::uint32_t readUs) {
        opportunities_ += missed + 1;
        lost_ += missed + !captured;
        if (captured) read_.add(readUs);
        if (elapsedMs - windowMs_ < 2000) return 0;

        const bool dropping = lost_ >= 4 && lost_ * 10 >= opportunities_;
        const bool expensiveRead = read_.samples > 0 && read_.averageMs() >= 10 &&
            slowRenders_ * 5 >= renders_;
        unsigned reason = 0;
        if (fps_ > FallbackFps && (dropping || expensiveRead)) {
            reason = (dropping ? 1u : 0u) | (expensiveRead ? 2u : 0u);
            fps_ -= 5;
            anchorMs_ = elapsedMs;
            lastSlot_ = 0;
        }
        windowMs_ = elapsedMs;
        opportunities_ = lost_ = renders_ = slowRenders_ = 0;
        read_ = {};
        return reason;
    }

    unsigned fps() const { return fps_; }

private:
    unsigned fps_ = TargetFps;
    std::uint32_t anchorMs_ = 0;
    int lastSlot_ = -1;
    std::uint32_t windowMs_ = 0;
    unsigned opportunities_ = 0, lost_ = 0, renders_ = 0, slowRenders_ = 0;
    Timing read_;
};
} // namespace video