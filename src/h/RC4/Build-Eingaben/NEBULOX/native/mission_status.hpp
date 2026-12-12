#pragma once

#include <cstdint>

namespace mission_control {

inline constexpr char ConfigPath[] = "sdmc:/config/MissionControl/missioncontrol.ini";

enum class Installation { Absent, Release0161, Other, Unreadable };

struct ModuleStatus {
    Installation installation = Installation::Unreadable;
    bool startupFlag = false;
    std::uint64_t pid = 0;
    std::uint32_t processResult = 0;
};

ModuleStatus inspectModule();

} // namespace mission_control
