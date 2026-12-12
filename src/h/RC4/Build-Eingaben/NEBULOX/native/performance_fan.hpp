#pragma once

#include <optional>
#include <switch.h>

namespace performance {

struct FanTemperatures {
    std::optional<float> socC;
    std::optional<float> boardC;
    std::optional<float> skinC;
};

struct FanState {
    std::optional<double> dutyPercent;
    std::optional<bool> automatic;
    FanTemperatures temperatures;
    Result result = 0;
};

FanState readFanState();
FanTemperatures readFanTemperatures();
Result enableAutomaticFanControl();

class FanBoost {
public:
    FanBoost() = default;
    ~FanBoost();
    FanBoost(const FanBoost&) = delete;
    FanBoost& operator=(const FanBoost&) = delete;

    Result start(u32 now);
    Result stop();
    FanState refresh();
    bool active() const { return active_; }
    u32 remainingMs(u32 now) const;

private:
    static constexpr u32 DurationMs = 15'000;
    FanController controller_{};
    bool active_ = false;
    u32 startedAt_ = 0;
};

} // namespace performance
