#include "homebrew_usb.hpp"
#include "sd_paths.hpp"

#include <array>
#include <cstdio>

namespace homebrew_usb {
namespace {
constexpr u64 ProgramId = 0x4200004E42584D54;
constexpr u64 StandaloneSysHaze = 0x0000000000000123;
constexpr const char* ModulePath = "sdmc:/atmosphere/contents/4200004E42584D54/exefs.nsp";
constexpr const char* MenuPort = "nbx:mt2";
constexpr const char* LegacyMenuPort = "nbx:mtp";
constexpr Result ProcessNotFound = MAKERESULT(15, 1);
constexpr u32 PollIntervalMs = 150;

bool companionPresent() {
    auto* file = std::fopen(ModulePath, "rb");
    if (!file) return false;
    std::array<char, 4> header{};
    const bool valid = std::fread(header.data(), 1, header.size(), file) == header.size() &&
                       header == std::array<char, 4>{'P', 'F', 'S', '0'};
    std::fclose(file);
    return valid;
}
} // namespace

Session::~Session() { closeLease(); }

void Session::closeLease() {
    if (lease_ != INVALID_HANDLE) {
        svcCloseHandle(lease_);
        lease_ = INVALID_HANDLE;
    }
}

void Session::leave() {
    if (!visible_) return;
    visible_ = false;
    attempted_ = false;
    closeLease();
    stopping_ = active();
    state_ = stopping_ ? State::Stopping : State::Idle;
}

void Session::launch() {
    attempted_ = true;
    if (!companionPresent()) {
        state_ = State::Missing;
        return;
    }

    u64 competingPid = 0;
    result_ = pmdmntInitialize();
    if (R_SUCCEEDED(result_)) {
        result_ = pmdmntGetProcessId(&competingPid, StandaloneSysHaze);
        pmdmntExit();
    }
    if (competingPid) {
        state_ = State::Busy;
        return;
    }
    if (R_FAILED(result_) && result_ != ProcessNotFound) {
        state_ = State::Failed;
        return;
    }

    result_ = pmshellInitialize();
    if (R_SUCCEEDED(result_)) {
        const NcmProgramLocation location{.program_id = ProgramId, .storageID = NcmStorageId_None, .pad = {}};
        result_ = pmshellLaunchProgram(0, &location, &pid_);
        pmshellExit();
    }
    if (R_FAILED(result_)) pid_ = 0;
    state_ = pid_ ? State::Starting : State::Failed;
}

void Session::checkProcess() {
    u64 current = 0;
    auto rc = pmdmntInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = pmdmntGetProcessId(&current, ProgramId);
        pmdmntExit();
    }
    if (rc != ProcessNotFound && (R_FAILED(rc) || current == pid_)) return;

    const bool closedByMenu = stopping_;
    closeLease();
    pid_ = 0;
    stopping_ = false;
    state_ = closedByMenu ? State::Idle : State::Failed;
    result_ = closedByMenu ? 0 : rc;
}

void Session::update(bool homebrewVisible, u32 now) {
    if (!homebrewVisible) leave();
    const bool entered = homebrewVisible && !visible_;
    visible_ = homebrewVisible;
    if (entered) result_ = 0;

    if (!entered && now - lastPoll_ < PollIntervalMs) return;
    lastPoll_ = now;
    if (pid_) checkProcess();
    if (!visible_ || stopping_) return;

    if (!attempted_) launch();
    if (pid_ && lease_ == INVALID_HANDLE) {
        Handle handle = INVALID_HANDLE;
        auto rc = svcConnectToNamedPort(&handle, MenuPort);
        if (R_FAILED(rc) && &nebulox::sd::layout() == &nebulox::sd::Legacy)
            rc = svcConnectToNamedPort(&handle, LegacyMenuPort);
        if (R_SUCCEEDED(rc)) {
            lease_ = handle;
            state_ = State::Available;
        }
    }
}

} // namespace homebrew_usb
