#pragma once

#include <SDL.h>
#include <atomic>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace home_music {
inline constexpr char Directory[] = "sdmc:/NEBULOX/music";
inline constexpr char OriginalSoundtrack[] = "Underground music.wav";

inline bool trackName(std::string_view name) {
    if (name.size() <= 4 || name.size() > 200 || name.front() == '.' ||
        name.find_first_of("/\\:\r\n") != name.npos || name.find('\0') != name.npos) return false;
    const auto suffix = name.substr(name.size() - 4);
    return suffix[0] == '.' && (suffix[1] == 'w' || suffix[1] == 'W') &&
           (suffix[2] == 'a' || suffix[2] == 'A') && (suffix[3] == 'v' || suffix[3] == 'V');
}

struct Track {
    long offset = 0, bytes = 0;
    int frequency = 0;
    Uint8 channels = 0;
};

std::optional<Track> inspect(std::FILE* file);

class Player {
public:
    ~Player() { stop(); }
    Player() = default;
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    enum class State { Off, Playing, Unreadable, DeviceError };
    State state() const { return state_; }
    void update(bool playing, const std::string& name, int volume);
    void stop();

private:
    static void callback(void* context, Uint8* stream, int length);
    State state_ = State::Off;
    SDL_AudioDeviceID device_ = 0;
    std::FILE* file_ = nullptr;
    Track track_;
    long remaining_ = 0;
    bool audioReady_ = false;
    std::atomic_bool readError_{false};
    std::atomic_int volume_{0};
    std::string name_;
};
}
