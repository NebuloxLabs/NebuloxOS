#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace save_transfer {

struct Progress {
    std::uint64_t bytes = 0, total = 0;
    std::optional<std::uint64_t> bytesPerSecond;
    float fill = 0;
    unsigned percent() const { return total ? static_cast<unsigned>(bytes * 100 / total) : 0; }
    bool payloadComplete() const { return total && bytes == total; }
    std::optional<std::uint64_t> secondsLeft() const {
        if (!bytesPerSecond || !*bytesPerSecond || !total || payloadComplete()) return {};
        return (total - bytes + *bytesPerSecond - 1) / *bytesPerSecond;
    }

    void update(std::uint64_t now, std::uint64_t sent, std::uint64_t size) {
        if (!size) return;
        bytes = std::min(sent, size);
        if (!total) {
            sampleAt_ = frameAt_ = now;
            sampleBytes_ = bytes;
        }
        total = size;
        const auto interval = now - sampleAt_;
        if (interval >= 750) {
            bytesPerSecond = (bytes - sampleBytes_) * 1000 / interval;
            sampleAt_ = now;
            sampleBytes_ = bytes;
        }
        // Ease toward the last measured fraction without displaying unsent bytes.
        const float fraction = static_cast<float>(bytes) / static_cast<float>(total);
        const auto step = std::min<std::uint64_t>(now - frameAt_, 180);
        fill += (fraction - fill) * (static_cast<float>(step) / 180.0f);
        frameAt_ = now;
    }

private:
    std::uint64_t sampleAt_ = 0, sampleBytes_ = 0, frameAt_ = 0;
};

} // namespace save_transfer
