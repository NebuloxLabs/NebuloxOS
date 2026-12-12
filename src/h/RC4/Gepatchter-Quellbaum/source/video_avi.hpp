#pragma once

#include "video_timing.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <span>

namespace video {
inline constexpr int ClipWidth = 1280;
inline constexpr int ClipHeight = 720;
inline constexpr int MaxSeconds = 60;
inline constexpr unsigned MaxFrames = TargetFps * MaxSeconds;

class AviWriter {
public:
    // The caller owns the seekable file and closes it after finish().
    bool begin(std::FILE* file, int width, int height);
    bool frame(std::span<const std::uint8_t> jpeg, std::uint32_t capturedMs);
    bool finish();
    unsigned frames() const { return count_; }
    FrameRate frameRate() const { return measuredRate(count_, firstMs_, lastMs_); }
    std::uint32_t captureSpanMs() const { return lastMs_ - firstMs_; }

private:
    struct Entry { std::uint32_t offset, size; };
    std::FILE* file_ = nullptr;
    std::array<Entry, MaxFrames> index_{};
    unsigned count_ = 0;
    std::uint32_t firstMs_ = 0, lastMs_ = 0, maxFrame_ = 0;
    long riffSize_ = 0, mainCount_ = 0, streamCount_ = 0, moviSize_ = 0;
    long microseconds_ = 0, bytesPerSecond_ = 0, streamScale_ = 0, streamRate_ = 0;
    bool good_ = false;

    void write(const void* data, std::size_t size);
    void code(const char (&value)[5]) { write(value, 4); }
    void u32(std::uint32_t value);
    long position();
    void patch(long offset, std::uint32_t value);
};
} // namespace video
