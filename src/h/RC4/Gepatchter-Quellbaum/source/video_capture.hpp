#pragma once

#include "video_avi.hpp"

#include <SDL.h>
#include <switch.h>
#include <atomic>
#include <memory>
#include <optional>
#include <string>

namespace video {

class DashboardRecorder {
public:
    struct Completion {
        std::string path;
        bool saved = false;
        unsigned frames = 0;
        std::uint32_t captureSpanMs = 0;
        FrameRate playbackRate;
        std::uint64_t bytes = 0;
        Timing resize, encode, write, finalize;
        unsigned captured = 0, missedSlots = 0, backpressure = 0, readErrors = 0;
        unsigned finalTarget = TargetFps, fallbackReason = 0;
        Timing readback, render;
        const char* stopReason = "requested";
        const char* workerError = "none";
        double actualFps() const { return frames > 1 && captureSpanMs ? playbackRate.fps() : 0; }
        double writeMiBps() const {
            const auto timeUs = write.totalUs + finalize.totalUs;
            return timeUs ? static_cast<double>(bytes) * 1'000'000 / timeUs / (1024 * 1024) : 0;
        }
    };

    DashboardRecorder() = default;
    ~DashboardRecorder();
    DashboardRecorder(const DashboardRecorder&) = delete;
    DashboardRecorder& operator=(const DashboardRecorder&) = delete;

    const char* start(SDL_Renderer* renderer, std::uint32_t ticks);
    void capture(SDL_Renderer* renderer, std::uint32_t ticks, float renderSeconds);
    void stop(const char* reason = "requested");
    void finish();
    bool busy() const { return running_; }
    bool recording() const { return running_ && !stopping_ && !done_.load(std::memory_order_acquire); }
    std::optional<Completion> poll();

private:
    enum class FrameState { Free, Ready, Encoding };
    struct Frame {
        std::unique_ptr<std::uint32_t[]> pixels;
        std::uint32_t capturedMs = 0;
        FrameState state = FrameState::Free;
    };

    std::array<Frame, 2> frames_{};
    Thread thread_{};
    Mutex mutex_{};
    CondVar available_{};
    std::atomic<bool> done_{false};
    bool running_ = false;
    bool stopping_ = false;
    int width_ = 0, height_ = 0;
    std::uint32_t lastAttemptMs_ = 0, started_ = 0;
    CaptureCadence cadence_;
    // Capture counters are owned by the main thread. Worker counters live in result_.
    unsigned captured_ = 0, missedSlots_ = 0, backpressure_ = 0, readErrors_ = 0, fallbackReason_ = 0;
    Timing readback_, render_;
    const char* stopReason_ = "requested";
    std::FILE* file_ = nullptr;
    std::string finalPath_, pendingPath_;
    Completion result_;

    static void run(void* context);
    Frame* nextFrame();
    void stopFor(const char* reason);
    void discard();
};
} // namespace video
