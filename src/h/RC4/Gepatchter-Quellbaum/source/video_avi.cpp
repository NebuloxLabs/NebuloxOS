#include "video_avi.hpp"

namespace video {
void AviWriter::write(const void* data, std::size_t size) {
    if (good_ && std::fwrite(data, 1, size, file_) != size) good_ = false;
}

void AviWriter::u32(std::uint32_t value) {
    const std::uint8_t data[]{static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8),
                              static_cast<std::uint8_t>(value >> 16), static_cast<std::uint8_t>(value >> 24)};
    write(data, sizeof(data));
}

long AviWriter::position() {
    if (!good_) return 0;
    const long offset = std::ftell(file_);
    if (offset >= 0) return offset;
    good_ = false;
    return 0;
}

void AviWriter::patch(long offset, std::uint32_t value) {
    const long end = position();
    if (!good_ || std::fseek(file_, offset, SEEK_SET) != 0) { good_ = false; return; }
    u32(value);
    if (std::fseek(file_, end, SEEK_SET) != 0) good_ = false;
}

bool AviWriter::begin(std::FILE* file, int width, int height) {
    if (!file || file_ || width <= 0 || width > 1920 || height <= 0 || height > 1080) return false;
    file_ = file;
    good_ = true;
    const std::uint32_t buffer = width * height * 3;
    code("RIFF"); riffSize_ = position(); u32(0); code("AVI ");
    code("LIST"); const long headerSize = position(); u32(0); code("hdrl");
    code("avih"); u32(56);
    microseconds_ = position(); u32(1'000'000 / TargetFps);
    bytesPerSecond_ = position(); u32(buffer * TargetFps); u32(0); u32(0x10);
    mainCount_ = position(); u32(0);
    u32(0); u32(1); u32(buffer); u32(width); u32(height);
    for (int i = 0; i < 4; ++i) u32(0);

    code("LIST"); const long streamSize = position(); u32(0); code("strl");
    code("strh"); u32(56); code("vids"); code("MJPG");
    u32(0); u32(0); u32(0);
    streamScale_ = position(); u32(1);
    streamRate_ = position(); u32(TargetFps); u32(0);
    streamCount_ = position(); u32(0);
    u32(buffer); u32(UINT32_MAX); u32(0); u32(0); u32(width | (height << 16));

    code("strf"); u32(40); u32(40); u32(width); u32(height);
    u32(1 | (24u << 16)); code("MJPG"); u32(buffer);
    for (int i = 0; i < 4; ++i) u32(0);
    patch(streamSize, position() - streamSize - 4);
    patch(headerSize, position() - headerSize - 4);

    code("LIST"); moviSize_ = position(); u32(0); code("movi");
    return good_;
}

bool AviWriter::frame(std::span<const std::uint8_t> jpeg, std::uint32_t capturedMs) {
    if (!good_ || count_ == index_.size() || jpeg.empty() || jpeg.size() > 2 * 1024 * 1024 ||
        (count_ && capturedMs <= lastMs_)) return false;
    const auto packet = position();
    // Include the final index when checking the classic AVI 2 GiB compatibility limit.
    if (!good_ || static_cast<std::uint64_t>(packet) + jpeg.size() + 17 + 16ULL * (count_ + 1) >= (1ULL << 31))
        return false;
    const auto offset = packet - moviSize_ - 4;
    code("00dc"); u32(jpeg.size()); write(jpeg.data(), jpeg.size());
    if (jpeg.size() % 2) {
        const std::uint8_t padding = 0;
        write(&padding, 1);
    }
    if (!good_) return false;
    if (!count_) firstMs_ = capturedMs;
    lastMs_ = capturedMs;
    maxFrame_ = std::max(maxFrame_, static_cast<std::uint32_t>(jpeg.size()));
    index_[count_++] = {static_cast<std::uint32_t>(offset), static_cast<std::uint32_t>(jpeg.size())};
    return true;
}

bool AviWriter::finish() {
    if (!good_ || count_ == 0) return false;
    patch(moviSize_, position() - moviSize_ - 4);
    code("idx1"); u32(count_ * 16);
    for (unsigned i = 0; i < count_; ++i) {
        code("00dc"); u32(0x10); u32(index_[i].offset); u32(index_[i].size);
    }
    const auto timing = frameRate();
    const auto interval = (1'000'000ULL * timing.scale + timing.rate / 2) / timing.rate;
    const auto bandwidth = ((maxFrame_ + 25ULL) * timing.rate + timing.scale - 1) / timing.scale;
    patch(microseconds_, static_cast<std::uint32_t>(interval));
    patch(bytesPerSecond_, static_cast<std::uint32_t>(std::min<std::uint64_t>(bandwidth, UINT32_MAX)));
    patch(streamScale_, timing.scale);
    patch(streamRate_, timing.rate);
    patch(mainCount_, count_);
    patch(streamCount_, count_);
    patch(riffSize_, position() - 8);
    const bool saved = good_ && std::fflush(file_) == 0;
    good_ = false;
    return saved;
}
} // namespace video
