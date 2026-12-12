#pragma once

#include <switch.h>

namespace homebrew_usb {

enum class State { Idle, Missing, Starting, Available, Stopping, Busy, Failed };

class Session {
public:
    ~Session();
    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void update(bool homebrewVisible, u32 now);
    void leave();
    State state() const { return state_; }
    bool active() const { return pid_ != 0 || lease_ != INVALID_HANDLE; }
    Result lastError() const { return result_; }

private:
    bool visible_ = false;
    bool attempted_ = false;
    bool stopping_ = false;
    Handle lease_ = INVALID_HANDLE;
    u64 pid_ = 0;
    u32 lastPoll_ = 0;
    State state_ = State::Idle;
    Result result_ = 0;

    void closeLease();
    void launch();
    void checkProcess();
};

} // namespace homebrew_usb
