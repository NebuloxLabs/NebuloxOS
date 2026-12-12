#include "performance_fan.hpp"

#include <array>
#include <cmath>

namespace performance {
namespace {

constexpr u32 FanPwmDevice = 0x3D000001;
constexpr u32 HasService = 65100;
constexpr u32 OpenPwmDevice = 2;
constexpr u32 GetPwmDutyCycle = 7;
constexpr Result Unavailable = MAKERESULT(Module_Libnx, LibnxError_NotFound);

bool servicePresent(const char* name, Result& result) {
    u8 registered = 0;
    const auto encoded = smEncodeName(name);
    result = tipcDispatchInOut(smGetServiceSessionTipc(), HasService, encoded, registered);
    if (R_FAILED(result)) return false;
    if (!(registered & 1)) {
        result = Unavailable;
        return false;
    }
    return true;
}

std::optional<float> validTemperature(float celsius) {
    if (!std::isfinite(celsius) || celsius < -40.0f || celsius > 125.0f) return std::nullopt;
    return celsius;
}

// The command list keeps each pointer write and repeated-start read on the
// same I2C transaction. Only temperature, status and range bytes are read.
void readTmp451(FanTemperatures& temperatures) {
    Result rc = 0;
    if (!servicePresent("i2c", rc) || R_FAILED(i2cInitialize())) return;
    I2cSession sensor{};
    if (R_SUCCEEDED(i2cOpenSession(&sensor, I2cDevice_Tmp451))) {
        constexpr std::array<u8, 6> registers{0x03, 0x02, 0x01, 0x10, 0x00, 0x15};
        std::array<u8, 30> commands{};
        for (std::size_t i = 0; i < registers.size(); ++i) {
            const auto offset = i * 5;
            commands[offset] = 0x40;
            commands[offset + 1] = 1;
            commands[offset + 2] = registers[i];
            commands[offset + 3] = 0xC1;
            commands[offset + 4] = 1;
        }
        std::array<u8, registers.size()> values{};
        if (R_SUCCEEDED(i2csessionExecuteCommandList(&sensor, values.data(), values.size(),
                                                    commands.data(), commands.size()))) {
            const auto decode = [&](std::size_t high) {
                const auto rangeOffset = (values[0] & 0x04) ? 64.0f : 0.0f;
                return validTemperature(values[high] - rangeOffset + (values[high + 1] >> 4) / 16.0f);
            };
            if (!(values[1] & 0x04)) temperatures.socC = decode(2);
            temperatures.boardC = decode(4);
        }
        i2csessionClose(&sensor);
    }
    i2cExit();
}

void readThermalControl(FanState& state) {
    Result rc = 0;
    if (!servicePresent("tc", rc) || R_FAILED(tcInitialize())) return;
    s32 milli = 0;
    bool enabled = false;
    if (R_SUCCEEDED(tcIsFanControlEnabled(&enabled))) state.automatic = enabled;
    if (R_SUCCEEDED(tcGetSkinTemperatureMilliC(&milli)))
        state.temperatures.skinC = validTemperature(milli / 1000.0f);
    tcExit();
}

struct PwmSessions {
    Service manager{};
    Service channel{};

    ~PwmSessions() {
        serviceClose(&channel);
        serviceClose(&manager);
    }
};

FanState readEnvironment() {
    FanState state;
    readTmp451(state.temperatures);
    readThermalControl(state);
    return state;
}

} // namespace

FanTemperatures readFanTemperatures() { return readEnvironment().temperatures; }

FanState readFanState() {
    auto state = readEnvironment();
    if (!servicePresent("pwm", state.result)) return state;

    PwmSessions pwm;
    state.result = smGetService(&pwm.manager, "pwm");
    if (R_FAILED(state.result)) return state;

    state.result = serviceDispatchIn(&pwm.manager, OpenPwmDevice, FanPwmDevice,
                                   .out_num_objects = 1, .out_objects = &pwm.channel);
    if (R_FAILED(state.result)) return state;

    double rawDuty = 0.0;
    state.result = serviceDispatchOut(&pwm.channel, GetPwmDutyCycle, rawDuty);
    if (R_SUCCEEDED(state.result) && std::isfinite(rawDuty) && rawDuty >= 0.0 && rawDuty <= 100.0) {
        // The Switch drives the fan with inverted PWM. This measures duty, not RPM.
        state.dutyPercent = 100.0 - rawDuty;
    }
    return state;
}

Result enableAutomaticFanControl() {
    Result rc = 0;
    if (!servicePresent("tc", rc)) return rc;
    rc = tcInitialize();
    if (R_FAILED(rc)) return rc;
    bool enabled = false;
    rc = tcIsFanControlEnabled(&enabled);
    if (R_SUCCEEDED(rc) && !enabled) {
        rc = tcEnableFanControl();
        if (R_SUCCEEDED(rc)) rc = tcIsFanControlEnabled(&enabled);
    }
    tcExit();
    if (R_SUCCEEDED(rc) && !enabled) return Unavailable;
    return rc;
}

FanBoost::~FanBoost() {
    if (active_) fanControllerClose(&controller_);
}

Result FanBoost::start(u32 now) {
    if (active_) return 0;
    const auto state = readEnvironment();
    if (!state.automatic.value_or(false) || !state.temperatures.socC) return Unavailable;
    Result rc = 0;
    if (!servicePresent("fan", rc)) return rc;
    rc = fanInitialize();
    if (R_FAILED(rc)) return rc;
    rc = fanOpenController(&controller_, FanPwmDevice);
    fanExit();
    if (R_FAILED(rc)) return rc;

    // The automatic thermal controller stays enabled throughout. A request
    // for full fan speed cannot reduce a concurrent firmware request.
    rc = fanControllerSetRotationSpeedLevel(&controller_, 1.0f);
    if (R_FAILED(rc)) {
        fanControllerClose(&controller_);
        return rc;
    }
    active_ = true;
    startedAt_ = now;
    return 0;
}

Result FanBoost::stop() {
    if (active_) {
        fanControllerClose(&controller_);
        active_ = false;
    }
    return enableAutomaticFanControl();
}

u32 FanBoost::remainingMs(u32 now) const {
    if (!active_) return 0;
    const auto age = now - startedAt_;
    return age < DurationMs ? DurationMs - age : 0;
}

FanState FanBoost::refresh() {
    if (!active_) return readFanState();
    auto state = readEnvironment();
    float level = 0;
    state.result = fanControllerGetRotationSpeedLevel(&controller_, &level);
    if (R_FAILED(state.result)) return state;
    if (!std::isfinite(level) || level < 0.0f || level > 1.0f) {
        state.result = Unavailable;
        return state;
    }
    state.dutyPercent = 100.0 * level;
    if (!state.automatic.value_or(false) || !state.temperatures.socC) {
        state.result = Unavailable;
        return state;
    }
    if (level < 0.99f) state.result = fanControllerSetRotationSpeedLevel(&controller_, 1.0f);
    return state;
}

} // namespace performance
