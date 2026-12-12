#include "performance_clock.hpp"

#include <algorithm>

/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 *
 * IPC layout adapted from sys-clk 2.0.1 common/include/sysclk and common/src/client/ipc.c.
 */

namespace performance {
namespace {

constexpr const char* ServiceName = "sys:clk";
constexpr u32 ApiVersion = 4;
constexpr u32 GetApiVersion = 0;
constexpr u32 GetCurrentContext = 2;
constexpr u32 SetOverride = 8;
constexpr u32 GetFrequencyList = 11;
constexpr Result InvalidSelection = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result Unavailable = MAKERESULT(Module_Libnx, LibnxError_NotFound);
constexpr Result Incompatible = MAKERESULT(Module_Libnx, LibnxError_IncompatSysVer);

struct SysClkContext {
    u8 enabled;
    u64 applicationId;
    u32 profile;
    u32 freqs[3];
    u32 realFreqs[3];
    std::array<u32, 3> overrideFreqs;
    u32 temps[3];
    s32 power[2];
    u32 ramLoad[2];
};

static_assert(sizeof(SysClkContext) == 88);
static_assert(offsetof(SysClkContext, applicationId) == 8);
static_assert(offsetof(SysClkContext, overrideFreqs) == 44);

struct ClockCommand {
    u32 module;
    u32 argument;
};

struct Connection {
    Service service{};
    ~Connection() { if (serviceIsActive(&service)) serviceClose(&service); }
};

ClockState readContext(Service& service) {
    ClockState state{};
    SysClkContext context{};
    state.result = serviceDispatchOut(&service, GetCurrentContext, context);
    if (R_FAILED(state.result)) {
        state.status = ClockStatus::Failed;
        return state;
    }
    if (context.enabled > 1 || context.profile > 4) {
        state.status = ClockStatus::Incompatible;
        state.result = Incompatible;
        return state;
    }
    state.status = context.enabled ? ClockStatus::Ready : ClockStatus::Disabled;
    state.applicationId = context.applicationId;
    state.profile = context.profile;
    state.overrideHz = context.overrideFreqs;
    std::copy_n(context.freqs, state.currentHz.size(), state.currentHz.begin());
    return state;
}

ClockState connect(Connection& connection) {
    ClockState state{};
    // Atmosphère's presence check does not wait for an absent service.
    u8 present = 0;
    const auto name = smEncodeName(ServiceName);
    state.result = tipcDispatchInOut(smGetServiceSessionTipc(), 65100, name, present);
    if (R_FAILED(state.result)) {
        state.status = ClockStatus::Failed;
        return state;
    }
    if (!(present & 1)) return state;

    state.result = smGetService(&connection.service, ServiceName);
    if (R_SUCCEEDED(state.result)) {
        u32 version = 0;
        state.result = serviceDispatchOut(&connection.service, GetApiVersion, version);
        if (R_SUCCEEDED(state.result)) {
            if (version == ApiVersion) return readContext(connection.service);
            state.status = ClockStatus::Incompatible;
            state.result = Incompatible;
            return state;
        }
    }
    state.status = ClockStatus::Failed;
    return state;
}

Result verifyContext(const ClockState& actual, const ClockState& expected, u32 module) {
    if (actual.status != ClockStatus::Ready)
        return R_FAILED(actual.result) ? actual.result : Unavailable;
    if (actual.applicationId != expected.applicationId || actual.profile != expected.profile ||
        actual.overrideHz[module] != expected.overrideHz[module]) return InvalidSelection;
    return 0;
}

Result verifyResetContext(const ClockState& actual, const ClockState& expected, unsigned accepted) {
    if (actual.status != ClockStatus::Ready)
        return R_FAILED(actual.result) ? actual.result : Unavailable;
    if (actual.applicationId != expected.applicationId || actual.profile != expected.profile)
        return InvalidSelection;

    for (std::size_t i = 0; i < expected.overrideHz.size(); ++i) {
        const auto hz = actual.overrideHz[i];
        // GetCurrentContext is sampled by sys-clk. Previously accepted clears
        // may still be reported at their old value until the next service tick.
        if (hz == expected.overrideHz[i] || ((accepted & (1u << i)) && hz == 0)) continue;
        return InvalidSelection;
    }
    return 0;
}

bool allowedRate(Clock clock, u32 profile, u32 hz) {
    if (!hz) return false;
    if (clock != Clock::Gpu) return true;

    // The verified stock sys-clk caps for the Erista target, from
    // ClockManager::GetMaxAllowedHz in sysmodule/src/clock_manager.cpp.
    constexpr u32 handheld = 0;
    constexpr u32 handheldChargingUsb = 2;
    if (profile == handheld) return hz <= 460'800'000;
    if (profile <= handheldChargingUsb) return hz <= 768'000'000;
    return true;
}

Result readFrequencyList(Service& service, Clock clock, u32 profile, ClockChoices& out) {
    ClockChoices choices{};
    const ClockCommand args{static_cast<u32>(clock), static_cast<u32>(choices.rates.size())};
    u32 count = 0;
    const Result rc = serviceDispatchInOut(&service, GetFrequencyList, args, count,
        .buffer_attrs = { SfBufferAttr_HipcAutoSelect | SfBufferAttr_Out },
        .buffers = { { choices.rates.data(), choices.rates.size() * sizeof(u32) } });
    if (R_FAILED(rc)) return rc;
    if (count > choices.rates.size()) return Incompatible;

    auto last = std::remove_if(choices.rates.begin(), choices.rates.begin() + count,
        [=](u32 hz) { return !allowedRate(clock, profile, hz); });
    std::sort(choices.rates.begin(), last);
    last = std::unique(choices.rates.begin(), last);
    choices.count = static_cast<std::size_t>(last - choices.rates.begin());
    std::fill(last, choices.rates.end(), 0);
    out = choices;
    return 0;
}

} // namespace

u32 stepClockChoice(const ClockChoices& choices, u32 selectedHz, u32 automaticHz, int direction) {
    const auto reference = selectedHz ? selectedHz : automaticHz;
    if (!direction || !reference || !choices.count) return selectedHz;
    const auto first = choices.rates.begin();
    const auto last = first + choices.count;

    if (direction > 0) {
        const auto next = std::upper_bound(first, last, reference);
        if (selectedHz && automaticHz > reference && (next == last || automaticHz <= *next)) return 0;
        return next == last ? selectedHz : *next;
    }
    const auto next = std::lower_bound(first, last, reference);
    if (selectedHz && automaticHz && automaticHz < reference && (next == first || automaticHz >= *(next - 1)))
        return 0;
    return next == first ? selectedHz : *(next - 1);
}

ClockState readClockState() {
    Connection connection;
    return connect(connection);
}

ClockResetResult resetClockOverrides(const ClockState& expected) {
    if (expected.status != ClockStatus::Ready) return {InvalidSelection};
    Connection connection;
    ClockResetResult outcome;
    auto current = connect(connection);
    outcome.result = verifyResetContext(current, expected, outcome.accepted);
    if (R_FAILED(outcome.result)) return outcome;

    for (u32 module = 0; module < expected.overrideHz.size(); ++module) {
        if (!expected.overrideHz[module]) continue;
        current = readContext(connection.service);
        outcome.result = verifyResetContext(current, expected, outcome.accepted);
        if (R_FAILED(outcome.result)) return outcome;
        const ClockCommand args{module, 0};
        outcome.result = serviceDispatchIn(&connection.service, SetOverride, args);
        if (R_FAILED(outcome.result)) return outcome;
        outcome.accepted |= 1u << module;
    }
    return outcome;
}

Result readClockChoices(Clock clock, const ClockState& expected, ClockChoices& out) {
    out = {};
    const u32 module = static_cast<u32>(clock);
    if (module >= expected.overrideHz.size() || expected.status != ClockStatus::Ready) return InvalidSelection;
    Connection connection;
    const auto current = connect(connection);
    const Result rc = verifyContext(current, expected, module);
    if (R_FAILED(rc)) return rc;
    return readFrequencyList(connection.service, clock, expected.profile, out);
}

Result applyClockOverride(Clock clock, u32 hz, const ClockState& expected) {
    const u32 module = static_cast<u32>(clock);
    if (module >= expected.overrideHz.size() || expected.status != ClockStatus::Ready) return InvalidSelection;
    Connection connection;
    Result rc = verifyContext(connect(connection), expected, module);
    if (R_FAILED(rc)) return rc;
    if (hz == expected.overrideHz[module]) return 0;
    if (hz) {
        ClockChoices choices{};
        rc = readFrequencyList(connection.service, clock, expected.profile, choices);
        if (R_FAILED(rc)) return rc;
        if (!std::binary_search(choices.rates.begin(), choices.rates.begin() + choices.count, hz))
            return InvalidSelection;
    }

    // The service is shared with other frontends. Recheck the active title,
    // power profile and override immediately before sending the write.
    rc = verifyContext(readContext(connection.service), expected, module);
    if (R_FAILED(rc)) return rc;
    const ClockCommand args{module, hz};
    return serviceDispatchIn(&connection.service, SetOverride, args);
}

} // namespace performance
