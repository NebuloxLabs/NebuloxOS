#include "sd_paths.hpp"
#include "video_capture.hpp"

#include <turbojpeg.h>
#include <algorithm>
#include <cerrno>
#include <ctime>
#include <fcntl.h>
#include <new>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace video {
namespace {
std::uint32_t elapsedUs(u64 since) {
    return static_cast<std::uint32_t>(armTicksToNs(armGetSystemTick() - since) / 1000);
}

class Downscale {
public:
    Downscale(int width, int height) : width_(width) {
        const int cropW = std::min(width, height * ClipWidth / ClipHeight);
        const int cropH = std::min(height, width * ClipHeight / ClipWidth);
        const int left = (width - cropW) / 2;
        const int top = (height - cropH) / 2;
        for (int x = 0; x < ClipWidth; ++x) columns_[x] = left + (2 * x + 1) * cropW / (2 * ClipWidth);
        for (int y = 0; y < ClipHeight; ++y) rows_[y] = top + (2 * y + 1) * cropH / (2 * ClipHeight);
    }

    void copy(const std::uint32_t* source, std::uint32_t* result) const {
        for (int y = 0; y < ClipHeight; ++y) {
            const auto* row = source + rows_[y] * width_;
            auto* output = result + y * ClipWidth;
            for (int x = 0; x < ClipWidth; ++x) output[x] = row[columns_[x]];
        }
    }

private:
    int width_;
    std::array<int, ClipWidth> columns_;
    std::array<int, ClipHeight> rows_;
};
} // namespace

DashboardRecorder::~DashboardRecorder() {
    finish();
    if (running_) threadClose(&thread_);
}

const char* DashboardRecorder::start(SDL_Renderer* renderer, std::uint32_t ticks) {
    if (busy()) return "Video wird noch gespeichert.";
    if (SDL_GetRendererOutputSize(renderer, &width_, &height_) != 0 ||
        width_ < 16 || height_ < 16 || width_ > 1920 || height_ > 1080) {
        return "Videoaufnahme für diese Bildgröße nicht verfügbar.";
    }
    const auto* directory = nebulox::sd::layout().videos;
    if (!nebulox::sd::ensureDirectory(directory))
        return "Video-Ordner auf microSD nicht beschreibbar.";

    const auto now = std::time(nullptr);
    const auto* local = std::localtime(&now);
    char stamp[24] = "Aufnahme";
    if (local) std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
    int descriptor = -1;
    for (int i = 0; i < 100; ++i) {
        char suffix[8]{};
        std::snprintf(suffix, sizeof(suffix), "-%02d", i);
        finalPath_ = std::string(directory) + "/NEBULOX-" + stamp + suffix + ".avi";
        pendingPath_ = finalPath_ + ".part";
        struct stat info{};
        if (stat(finalPath_.c_str(), &info) == 0) continue;
        descriptor = open(pendingPath_.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (descriptor >= 0 || errno != EEXIST) break;
    }
    if (descriptor < 0) return "Videodatei auf microSD konnte nicht angelegt werden.";
    file_ = fdopen(descriptor, "wb");
    if (!file_) {
        close(descriptor);
        discard();
        return "Videodatei konnte nicht geöffnet werden.";
    }
    for (auto& frame : frames_) {
        frame = {};
        frame.pixels.reset(new (std::nothrow) std::uint32_t[static_cast<size_t>(width_) * height_]);
        if (!frame.pixels) {
            discard();
            return "Für die Videoaufnahme ist nicht genügend Arbeitsspeicher frei.";
        }
    }

    started_ = ticks;
    lastAttemptMs_ = 0;
    cadence_ = {};
    captured_ = missedSlots_ = backpressure_ = readErrors_ = fallbackReason_ = 0;
    readback_ = render_ = {};
    stopReason_ = "requested";
    result_ = {};
    stopping_ = false;
    done_.store(false, std::memory_order_relaxed);
    Result rc = threadCreate(&thread_, run, this, nullptr, 0x20000, 0x31, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread_);
        if (R_SUCCEEDED(rc)) {
            running_ = true;
            return nullptr;
        }
        threadClose(&thread_);
    }
    discard();
    return "Video-Encoder konnte nicht gestartet werden.";
}

void DashboardRecorder::discard() {
    if (file_) std::fclose(std::exchange(file_, nullptr));
    std::remove(pendingPath_.c_str());
    for (auto& frame : frames_) frame = {};
}

void DashboardRecorder::capture(SDL_Renderer* renderer, std::uint32_t ticks, float renderSeconds) {
    if (!recording()) return;
    const auto elapsed = ticks - started_;
    cadence_.observeRender(renderSeconds);
    render_.add(static_cast<std::uint32_t>(std::clamp(renderSeconds, 0.0f, 1.0f) * 1'000'000));
    if (elapsed >= MaxSeconds * 1000) { stopFor("duration-limit"); return; }
    const int missed = cadence_.due(elapsed);
    if (missed < 0) return;
    missedSlots_ += static_cast<unsigned>(missed);
    if ((captured_ || backpressure_) && elapsed - lastAttemptMs_ > 1000) {
        stopFor("render-gap");
        return;
    }
    lastAttemptMs_ = elapsed;

    auto slot = frames_.end();
    if (mutexTryLock(&mutex_)) {
        slot = std::find_if(frames_.begin(), frames_.end(),
                            [](const Frame& frame) { return frame.state == FrameState::Free; });
        mutexUnlock(&mutex_);
    }
    if (slot == frames_.end()) {
        ++backpressure_;
        fallbackReason_ |= cadence_.observeAttempt(elapsed, static_cast<unsigned>(missed), false, 0);
        return;
    }

    // The worker never accesses a free slot. The render thread publishes it after the readback.
    int width = 0, height = 0;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0 || width != width_ || height != height_) {
        stopFor("surface-changed");
        return;
    }
    const SDL_Rect area{0, 0, width, height};
    const auto startRead = armGetSystemTick();
    const int rc = SDL_RenderReadPixels(renderer, &area, SDL_PIXELFORMAT_RGBA32, slot->pixels.get(), width * 4);
    const auto readUs = elapsedUs(startRead);
    readback_.add(readUs);
    if (rc != 0) {
        ++readErrors_;
        stopFor("readback-failed");
        return;
    }
    ++captured_;
    fallbackReason_ |= cadence_.observeAttempt(elapsed, static_cast<unsigned>(missed), true, readUs);
    mutexLock(&mutex_);
    slot->capturedMs = elapsed;
    slot->state = FrameState::Ready;
    condvarWakeOne(&available_);
    mutexUnlock(&mutex_);
}

void DashboardRecorder::stop(const char* reason) { stopFor(reason); }

void DashboardRecorder::stopFor(const char* reason) {
    if (!running_ || stopping_) return;
    mutexLock(&mutex_);
    stopReason_ = reason;
    stopping_ = true;
    condvarWakeOne(&available_);
    mutexUnlock(&mutex_);
}

void DashboardRecorder::finish() {
    if (!running_) return;
    stop();
    threadWaitForExit(&thread_);
}

std::optional<DashboardRecorder::Completion> DashboardRecorder::poll() {
    if (!running_ || !done_.load(std::memory_order_acquire)) return std::nullopt;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    running_ = false;
    for (auto& frame : frames_) frame = {};
    result_.captured = captured_;
    result_.missedSlots = missedSlots_;
    result_.backpressure = backpressure_;
    result_.readErrors = readErrors_;
    result_.finalTarget = cadence_.fps();
    result_.fallbackReason = fallbackReason_;
    result_.readback = readback_;
    result_.render = render_;
    result_.stopReason = stopReason_;
    return std::move(result_);
}

DashboardRecorder::Frame* DashboardRecorder::nextFrame() {
    mutexLock(&mutex_);
    while (true) {
        Frame* oldest = nullptr;
        for (auto& frame : frames_)
            if (frame.state == FrameState::Ready && (!oldest || frame.capturedMs < oldest->capturedMs)) oldest = &frame;
        if (oldest) {
            oldest->state = FrameState::Encoding;
            mutexUnlock(&mutex_);
            return oldest;
        }
        if (stopping_) {
            mutexUnlock(&mutex_);
            return nullptr;
        }
        condvarWait(&available_, &mutex_);
    }
}

void DashboardRecorder::run(void* context) {
    auto& recorder = *static_cast<DashboardRecorder*>(context);
    auto& stats = recorder.result_;
    AviWriter writer;
    // Buffer on the worker only and retain the existing two raw frame slots.
    constexpr std::size_t BufferBytes = 64 * 1024;
    const auto writeBuffer = std::unique_ptr<char[]>(new (std::nothrow) char[BufferBytes]);
    if (writeBuffer) std::setvbuf(recorder.file_, writeBuffer.get(), _IOFBF, BufferBytes);

    auto encoder = tjInitCompress();
    const auto capacity = tjBufSize(ClipWidth, ClipHeight, TJSAMP_420);
    auto* jpeg = capacity <= INT32_MAX ? tjAlloc(static_cast<int>(capacity)) : nullptr;
    const bool resize = recorder.width_ != ClipWidth || recorder.height_ != ClipHeight;
    const auto resized = std::unique_ptr<std::uint32_t[]>(
        resize ? new (std::nothrow) std::uint32_t[ClipWidth * ClipHeight] : nullptr);
    const Downscale scale(recorder.width_, recorder.height_);
    bool okay = encoder && jpeg && (!resize || resized) && writer.begin(recorder.file_, ClipWidth, ClipHeight);
    if (!okay) stats.workerError = "initialize";
    while (okay) {
        auto* frame = recorder.nextFrame();
        if (!frame) break;
        const auto date = frame->capturedMs;
        const auto* pixels = frame->pixels.get();
        if (resize) {
            const auto start = armGetSystemTick();
            scale.copy(pixels, resized.get());
            stats.resize.add(elapsedUs(start));
            pixels = resized.get();
        }

        unsigned long size = capacity;
        const auto startEncode = armGetSystemTick();
        okay = tjCompress2(encoder, reinterpret_cast<const unsigned char*>(pixels),
                           ClipWidth, ClipWidth * 4, ClipHeight, TJPF_RGBA, &jpeg, &size,
                           TJSAMP_420, 82, TJFLAG_NOREALLOC | TJFLAG_FASTDCT) == 0;
        stats.encode.add(elapsedUs(startEncode));
        mutexLock(&recorder.mutex_);
        frame->state = FrameState::Free;
        mutexUnlock(&recorder.mutex_);
        if (!okay) { stats.workerError = "encode"; break; }

        const auto startWrite = armGetSystemTick();
        // Timestamp every real frame once. Unavailable capture slots have no video payload.
        okay = writer.frame({jpeg, size}, date);
        stats.write.add(elapsedUs(startWrite));
        if (okay) stats.bytes += size;
        else stats.workerError = "write";
    }
    if (encoder) tjDestroy(encoder);
    if (jpeg) tjFree(jpeg);
    stats.frames = writer.frames();
    stats.captureSpanMs = writer.captureSpanMs();
    stats.playbackRate = writer.frameRate();
    const auto startFinalize = armGetSystemTick();
    const bool complete = okay && writer.finish();
    const bool closed = std::fclose(std::exchange(recorder.file_, nullptr)) == 0;
    stats.finalize.add(elapsedUs(startFinalize));
    if (complete && closed) {
        struct stat info{};
        const bool saved = stat(recorder.finalPath_.c_str(), &info) != 0 && errno == ENOENT &&
                           std::rename(recorder.pendingPath_.c_str(), recorder.finalPath_.c_str()) == 0;
        stats.path = saved ? recorder.finalPath_ : recorder.pendingPath_;
        stats.saved = saved;
        if (!saved) stats.workerError = "rename";
    } else {
        if (okay) stats.workerError = stats.frames ? "finalize" : "no-frames";
        std::remove(recorder.pendingPath_.c_str());
    }
    recorder.done_.store(true, std::memory_order_release);
}
} // namespace video
