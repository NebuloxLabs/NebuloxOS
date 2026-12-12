#include "home_music.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace home_music {
namespace {
unsigned word(const Uint8* p) { return p[0] | p[1] << 8; }
Uint32 number(const Uint8* p) { return word(p) | (static_cast<Uint32>(word(p + 2)) << 16); }
}

std::optional<Track> inspect(std::FILE* file) {
    if (!file || std::fseek(file, 0, SEEK_END) != 0) return {};
    const auto length = std::ftell(file);
    if (length < 44 || length > 512L * 1024 * 1024 || std::fseek(file, 0, SEEK_SET) != 0) return {};
    std::array<Uint8, 16> data{};
    if (std::fread(data.data(), 1, 12, file) != 12 || std::memcmp(data.data(), "RIFF", 4) != 0 ||
        std::memcmp(data.data() + 8, "WAVE", 4) != 0 || number(data.data() + 4) != static_cast<Uint32>(length - 8))
        return {};
    Track out{};
    for (unsigned chunks = 0; chunks < 128; ++chunks) {
        const auto start = std::ftell(file);
        if (start < 12 || start > length - 8 || std::fread(data.data(), 1, 8, file) != 8) return {};
        const auto bytes = number(data.data() + 4);
        const auto payload = start + 8;
        if (bytes > static_cast<Uint32>(length - payload)) return {};
        const auto next = payload + static_cast<long>(bytes) + static_cast<long>(bytes & 1);
        if (next > length) return {};
        if (std::memcmp(data.data(), "fmt ", 4) == 0) {
            if (out.frequency || bytes < 16 || std::fread(data.data(), 1, 16, file) != 16) return {};
            const auto channels = word(data.data() + 2);
            const auto frequency = number(data.data() + 4);
            if (word(data.data()) != 1 || (channels != 1 && channels != 2) ||
                (frequency != 44100 && frequency != 48000) || word(data.data() + 14) != 16 ||
                word(data.data() + 12) != 2 * channels || number(data.data() + 8) != frequency * 2 * channels) return {};
            out.channels = static_cast<Uint8>(channels);
            out.frequency = static_cast<int>(frequency);
        } else if (std::memcmp(data.data(), "data", 4) == 0) {
            if (!out.frequency || bytes < static_cast<Uint32>(out.frequency * out.channels / 5) || bytes % (2 * out.channels)) return {};
            out.offset = payload;
            out.bytes = static_cast<long>(bytes);
            return out;
        }
        if (std::fseek(file, static_cast<long>(next), SEEK_SET) != 0) return {};
    }
    return {};
}

void Player::callback(void* context, Uint8* stream, int length) {
    auto& player = *static_cast<Player*>(context);
    std::memset(stream, 0, static_cast<std::size_t>(length));
    if (player.readError_) return;
    std::array<Uint8, 4096> input{};
    while (length > 0) {
        if (player.remaining_ == 0) {
            if (std::fseek(player.file_, player.track_.offset, SEEK_SET) != 0) {
                player.readError_ = true;
                return;
            }
            player.remaining_ = player.track_.bytes;
        }
        const auto count = static_cast<int>(std::min<long>({player.remaining_, length, static_cast<long>(input.size())}));
        if (std::fread(input.data(), 1, count, player.file_) != static_cast<std::size_t>(count)) {
            player.readError_ = true;
            return;
        }
        SDL_MixAudioFormat(stream, input.data(), AUDIO_S16LSB, count, player.volume_.load(std::memory_order_relaxed));
        stream += count;
        length -= count;
        player.remaining_ -= count;
    }
}

void Player::stop() {
    if (device_) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
    }
    if (file_) {
        std::fclose(file_);
        file_ = nullptr;
    }
    if (audioReady_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audioReady_ = false;
    }
    readError_ = false;
    name_.clear();
    state_ = State::Off;
}

void Player::update(bool playing, const std::string& name, int volume) {
    if (!playing || name.empty()) { stop(); return; }
    const int level = std::clamp(volume, 0, 100) * SDL_MIX_MAXVOLUME / 100;
    if (name == name_) {
        if (device_) {
            volume_.store(level, std::memory_order_relaxed);
            if (readError_.load(std::memory_order_relaxed)) {
                stop();
                name_ = name;
                state_ = State::Unreadable;
            }
        }
        return;
    }
    stop();
    name_ = name;
    state_ = State::Unreadable;
    if (!trackName(name)) return;
    file_ = std::fopen((std::string(Directory) + '/' + name).c_str(), "rb");
    const auto info = inspect(file_);
    if (!info || std::fseek(file_, info->offset, SEEK_SET) != 0) {
        if (file_) std::fclose(file_);
        file_ = nullptr;
        return;
    }
    track_ = *info;
    remaining_ = track_.bytes;
    volume_ = level;
    state_ = State::DeviceError;
    audioReady_ = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
    if (audioReady_) {
        const char* driver = SDL_GetCurrentAudioDriver();
        if (driver && std::strcmp(driver, "dummy") != 0) {
            SDL_AudioSpec desired{};
            desired.freq = track_.frequency;
            desired.format = AUDIO_S16LSB;
            desired.channels = track_.channels;
            desired.samples = 1024;
            desired.callback = callback;
            desired.userdata = this;
            device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, nullptr, 0);
        }
    }
    if (device_) {
        state_ = State::Playing;
        SDL_PauseAudioDevice(device_, 0);
    } else {
        stop();
        name_ = name;
        state_ = State::DeviceError;
    }
}
}
