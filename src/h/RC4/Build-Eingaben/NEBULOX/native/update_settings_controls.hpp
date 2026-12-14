#pragma once

#include <array>

namespace update_settings_controls {

enum Command : int { Automatic, CheckOnline, CheckLocal, InstallOnline, Restart, ConfirmBoot };

struct Control {
    Command command;
    int row, column;
    bool enabled;
};

constexpr auto controls(bool onlineInstall, bool busy, bool recovering, bool trial, bool installed, bool available) {
    const bool ready = !busy && !recovering && !trial;
    return std::array{
        Control{Automatic, 1, 1, ready},
        Control{CheckOnline, 1, 2, ready},
        Control{CheckLocal, 2, 1, ready && !installed},
        Control{installed ? Restart : InstallOnline, 2, 2, ready && (installed || (onlineInstall && available))}
    };
}

} // namespace update_settings_controls
