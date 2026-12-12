#pragma once

#include <array>
#include <cstddef>
#include <switch.h>

namespace performance {

enum class Clock : u32 { Cpu, Gpu, Memory };
enum class ClockStatus { Missing, Ready, Disabled, Incompatible, Failed };

struct ClockState {
    ClockStatus status = ClockStatus::Missing;
    Result result = 0;
    u64 applicationId = 0;
    u32 profile = 0;
    std::array<u32, 3> overrideHz{};
    std::array<u32, 3> currentHz{};
};

struct PendingClockOverride {
    u64 applicationId;
    u32 profile;
    std::size_t module;
    u32 requestedHz, previousHz;

    bool sameContext(const ClockState& state) const {
        return state.status == ClockStatus::Ready && state.applicationId == applicationId &&
               state.profile == profile;
    }
    bool confirmed(const ClockState& state) const {
        return sameContext(state) && state.overrideHz[module] == requestedHz;
    }
    bool conflicts(const ClockState& state) const {
        return state.status == ClockStatus::Ready &&
               (!sameContext(state) ||
                (state.overrideHz[module] != previousHz && state.overrideHz[module] != requestedHz));
    }
};

struct ClockChoices {
    std::array<u32, 32> rates{};
    std::size_t count = 0;
};

struct ClockResetResult {
    Result result = 0;
    unsigned accepted = 0;
};

// Zero represents Automatik. The effective reference orders it among the rated steps.
u32 stepClockChoice(const ClockChoices& choices, u32 selectedHz, u32 automaticHz, int direction);
ClockState readClockState();
ClockResetResult resetClockOverrides(const ClockState& expected);
Result readClockChoices(Clock clock, const ClockState& expected, ClockChoices& out);
Result applyClockOverride(Clock clock, u32 hz, const ClockState& expected);

} // namespace performance
