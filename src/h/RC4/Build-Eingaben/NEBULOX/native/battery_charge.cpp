#include "battery_charge.hpp"

#include <array>

namespace battery {
namespace {

constexpr u64 Refresh = 250'000'000;
constexpr u64 Retry = 2'000'000'000;
constexpr u32 HasService = 65100;

// BQ24193 REG08 is read-only. The first transfer selects the register,
// and the repeated-start transfer reads it without writing any settings.
Result readStatus(I2cSession& charger, u8& status) {
    constexpr u8 SystemStatusRegister = 0x08;
    constexpr std::array<u8, 5> read{0x40, 1, SystemStatusRegister, 0xC1, 1};
    return i2csessionExecuteCommandList(&charger, &status, sizeof(status), read.data(), read.size());
}

bool isCharging(u8 status) {
    const auto phase = (status >> 4) & 3;
    const bool inputGood = (status & 0x04) != 0;
    const bool otg = (status & 0xC0) == 0xC0;
    return inputGood && !otg && (phase == 1 || phase == 2);
}

bool i2cAvailable() {
    const auto name = smEncodeName("i2c");
    u8 registered = 0;
    return R_SUCCEEDED(tipcDispatchInOut(smGetServiceSessionTipc(), HasService, name, registered)) &&
           (registered & 1);
}

} // namespace

ChargeMonitor::~ChargeMonitor() {
    if (!started_) return;
    stop_.store(true);
    ueventSignal(&wake_);
    threadWaitForExit(&worker_);
    threadClose(&worker_);
}

void ChargeMonitor::setVisible(bool visible) {
    if (visible_.exchange(visible) == visible) return;
    charging_.store(false);
    if (!attempted_ && visible) {
        attempted_ = true;
        ueventCreate(&wake_, true);
        if (R_SUCCEEDED(threadCreate(&worker_, run, this, nullptr, 0x4000, 0x2C, -2))) {
            started_ = R_SUCCEEDED(threadStart(&worker_));
            if (!started_) threadClose(&worker_);
        }
    }
    if (started_) ueventSignal(&wake_);
}

void ChargeMonitor::run(void* context) {
    auto& monitor = *static_cast<ChargeMonitor*>(context);
    while (!monitor.stop_.load()) {
        if (!monitor.visible_.load()) {
            waitSingle(waiterForUEvent(&monitor.wake_), UINT64_MAX);
            continue;
        }

        if (i2cAvailable() && R_SUCCEEDED(i2cInitialize())) {
            I2cSession charger{};
            if (R_SUCCEEDED(i2cOpenSession(&charger, I2cDevice_Bq24193))) {
                while (monitor.visible_.load() && !monitor.stop_.load()) {
                    u8 status = 0;
                    if (R_FAILED(readStatus(charger, status))) {
                        monitor.charging_.store(false);
                        break;
                    }
                    monitor.charging_.store(monitor.visible_.load() && isCharging(status));
                    waitSingle(waiterForUEvent(&monitor.wake_), Refresh);
                }
                i2csessionClose(&charger);
            }
            i2cExit();
        }

        monitor.charging_.store(false);
        if (monitor.visible_.load() && !monitor.stop_.load()) waitSingle(waiterForUEvent(&monitor.wake_), Retry);
    }
}

} // namespace battery
