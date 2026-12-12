#pragma once

#include <atomic>
#include <switch.h>

namespace battery {

class ChargeMonitor {
public:
    ChargeMonitor() = default;
    ~ChargeMonitor();
    ChargeMonitor(const ChargeMonitor&) = delete;
    ChargeMonitor& operator=(const ChargeMonitor&) = delete;

    void setVisible(bool visible);
    bool charging() const { return visible_.load() && charging_.load(); }

private:
    static void run(void* context);

    Thread worker_{};
    UEvent wake_{};
    bool attempted_ = false, started_ = false;
    std::atomic<bool> visible_{false}, charging_{false}, stop_{false};
};

} // namespace battery
