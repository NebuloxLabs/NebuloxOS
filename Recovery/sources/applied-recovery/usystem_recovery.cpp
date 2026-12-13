#include "home_recovery_horizon.hpp"

extern "C" int nebuloxRecoveryBeforeHome(const char** reason) {
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) { *reason = "sd-not-mounted"; return -1; }
    home_recovery::HorizonStorage storage(*sd);
    const auto report = home_recovery::beforeHome(storage);
    *reason = report.reason;
    switch (report.status) {
        case home_recovery::Status::Idle:
        case home_recovery::Status::Restored:
        case home_recovery::Status::Confirmed: return 0;
        case home_recovery::Status::RebootRequired: return 1;
        default: return -1;
    }
}

extern "C" bool nebuloxRecoveryMayRelaunchHome() {
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return false;
    home_recovery::HorizonStorage storage(*sd);
    const auto status = home_recovery::inspect(storage).status;
    return status == home_recovery::Status::Confirmed || status == home_recovery::Status::Restored;
}
