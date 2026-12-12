#pragma once

#include "official_qr.hpp"
#include "support_download.hpp"

#include <array>

namespace support_links {

enum class Topic { Clock, Fan, Mission };

struct Source {
    const char* label;
    const char* address;
    Qr qr;
};

struct TopicInfo {
    const char* title;
    const char* description;
    std::array<Source, 2> sources;
    const support_download::Asset* asset = nullptr;
};

inline constexpr support_download::Asset SysClkArchive{
    "https://github.com/retronx-team/sys-clk/releases/download/2.0.1/sys-clk-2.0.1-21fix.zip",
    "sys-clk-2.0.1-21fix.zip", 3325359,
    "2099d960644afb07564b803d5b06bd37554cb186d5bac8868da96307148a5cd7"
};
inline constexpr support_download::Asset MissionArchive{
    "https://github.com/ndeadly/MissionControl/releases/download/v0.16.1/MissionControl-0.16.1-master-47e5d82e.zip",
    "MissionControl-0.16.1-master-47e5d82e.zip", 204940,
    "d62f955f3c4545167b24ea7b6f446a06cd7cd03d5470bf279acf41e7d6ec8379"
};

inline constexpr std::array<TopicInfo, 3> Topics{{
    {"sys-clk · GitHub & Hilfe",
     "Prüfe deine Firmware und Atmosphère selbst in den Release-Hinweisen. NEBULØX kann die Kompatibilität nicht bestätigen. Die ZIP landet in NEBULOX/downloads.",
     {{{"Offizielle Releases", "github.com/retronx-team/sys-clk/releases", SysClkReleases},
       {"Firmware 23.0.0 · Projekt-Issue", "github.com/retronx-team/sys-clk/issues/114", SysClkCompatibility}}},
     &SysClkArchive},
    {"Lüfteranzeige · GitHub & Hilfe",
     "NEBULØX liest die Ansteuerung über den PWM-Systemdienst der Switch. Die Anzeige benötigt kein Zusatzmodul. Der Prozentwert zeigt die Ansteuerung.",
     {{{"Lüfter-API · libnx", "github.com/switchbrew/libnx", FanLibnx},
       {"PWM-Auslesung · Referenzcode", "github.com/masagrator/Status-Monitor-Overlay", FanPwm}}}},
    {"MissionControl · GitHub & Hilfe",
     "Prüfe deine Firmware und Atmosphère selbst in den Release-Hinweisen. NEBULØX kann die Kompatibilität nicht bestätigen. Die ZIP landet in NEBULOX/downloads.",
     {{{"Offizielle Releases", "github.com/ndeadly/MissionControl/releases", MissionReleases},
       {"Einrichtung & Voraussetzungen", "github.com/ndeadly/MissionControl#installation", MissionRequirements}}},
     &MissionArchive},
}};

} // namespace support_links
