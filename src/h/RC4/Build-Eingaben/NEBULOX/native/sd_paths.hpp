#pragma once

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <sys/stat.h>

namespace nebulox::sd {

// External paths (Atmosphere, uLaunch and Homebrew tools) are owned by their consumers.
#define NBX_ROOT "/NEBULOX"
#define NBX_SD "sdmc:" NBX_ROOT
inline constexpr char Root[] = NBX_SD;
inline constexpr char Mods[] = NBX_SD "/mods";
inline constexpr char ManagedModsSuffix[] = NBX_ROOT "/mods/managed";
inline constexpr char Shield[] = NBX_SD "/network-shield";
inline constexpr char ShieldGate[] = NBX_SD "/network-shield/online-gate";
inline constexpr char Cheats[] = NBX_SD "/cheats";
inline constexpr char CheatDatabase[] = NBX_SD "/cheats/database";
inline constexpr char CheatSettings[] = NBX_SD "/cheats/settings";
inline constexpr char CheatToggles[] = NBX_SD "/cheats/settings/toggles_v2.json";
inline constexpr char CheatTogglesPending[] = NBX_SD "/cheats/settings/toggles_v2.json.tmp";
inline constexpr char CheatTogglesRecovery[] = NBX_SD "/cheats/settings/toggles_v2.json.nebulox.commit.old";
inline constexpr char CheatInbox[] = NBX_SD "/cheats/inbox";
inline constexpr char Downloads[] = NBX_SD "/downloads";
inline constexpr char InstallBackupsSuffix[] = NBX_ROOT "/install-backups";
inline constexpr char SaveBackups[] = NBX_SD "/save-backups";
inline constexpr char Backgrounds[] = NBX_SD "/Hintergrundbilder";
inline constexpr char Collections[] = NBX_SD "/config/game-collections-v1";
inline constexpr char Wallpapers[] = NBX_SD "/themes/wallpapers";
inline constexpr char DisplayProfiles[] = NBX_SD "/config/display-profiles-v1";

struct Layout {
    const char* config;
    const char* settings;
    const char* settingsPending;
    const char* settingsBackup;
    const char* theme;
    const char* favorites;
    const char* gameCards;
    const char* security;
    const char* logs;
    const char* lifecycleLog;
    const char* memoryLog;
    const char* videos;
    const char* screenshots;
    const char* updates;
};

#define NBX_LEGACY_CONFIG "sdmc:/config/NEBULOX_HOME_TEST"
inline constexpr char LegacyHome[] = "sdmc:/nebulox-native-home";
inline constexpr Layout Legacy{
    NBX_LEGACY_CONFIG, NBX_LEGACY_CONFIG "/settings", NBX_LEGACY_CONFIG "/settings.tmp",
    NBX_LEGACY_CONFIG "/settings.bak", NBX_LEGACY_CONFIG "/theme-v1.cfg",
    NBX_LEGACY_CONFIG "/game-favorites", NBX_LEGACY_CONFIG "/game-cards",
    LegacyHome, LegacyHome, "sdmc:/nebulox-native-home/home-lifecycle.log", "sdmc:/nebulox-native-home/memory.log",
    "sdmc:/switch/NEBULOX/videos", "sdmc:/switch/NEBULOX/screenshots", "sdmc:/switch/NEBULOX/updates"
};
#undef NBX_LEGACY_CONFIG

#define NBX_CONFIG NBX_SD "/config"
#define NBX_LOGS NBX_SD "/logs/native-home"
inline constexpr Layout Central{
    NBX_CONFIG, NBX_CONFIG "/settings", NBX_CONFIG "/settings.tmp", NBX_CONFIG "/settings.bak",
    NBX_CONFIG "/theme-v1.cfg", NBX_CONFIG "/game-favorites", NBX_CONFIG "/game-cards",
    NBX_CONFIG "/security", NBX_LOGS, NBX_LOGS "/home-lifecycle.log", NBX_LOGS "/memory.log",
    NBX_SD "/media/videos", NBX_SD "/media/screenshots", NBX_SD "/updates"
};
#undef NBX_CONFIG
#undef NBX_LOGS

inline constexpr std::string_view MarkerSuffix = NBX_ROOT "/layout-v1";
inline constexpr std::string_view MarkerMagic = "NEBULOX-SD/1\n";
#undef NBX_SD
#undef NBX_ROOT

inline std::string onVolume(std::string_view volume, std::string_view path) {
    return std::string(volume) + std::string(path.substr(sizeof("sdmc:") - 1));
}

inline bool centralLayout(std::string_view volume) {
    const auto marker = std::string(volume) + std::string(MarkerSuffix);
    if (auto* file = std::fopen(marker.c_str(), "rb")) {
        char data[96];
        const auto size = std::fread(data, 1, sizeof(data), file);
        const bool ok = !std::ferror(file);
        std::fclose(file);
        const std::string_view contents(data, size);
        return ok && size == MarkerMagic.size() + 65 && contents.starts_with(MarkerMagic) &&
               contents.back() == '\n' &&
               contents.substr(MarkerMagic.size(), 64).find_first_not_of("0123456789ABCDEFabcdef") == std::string_view::npos;
    }
    if (errno != ENOENT) return false;
    // Before a committed migration, existing writable datasets keep one authoritative layout.
    for (const char* directory : {Legacy.config, Legacy.logs, Legacy.videos, Legacy.screenshots, Legacy.updates}) {
        struct stat entry{};
        if (::stat(onVolume(volume, directory).c_str(), &entry) == 0 || errno != ENOENT) return false;
    }
    return true;
}

inline const Layout& layout() {
    static const auto& selected = centralLayout("sdmc:") ? Central : Legacy;
    return selected;
}

inline bool ensureDirectory(std::string_view directory) {
    const auto mount = directory.find(":/");
    if (mount == std::string_view::npos || directory.empty()) return false;
    for (auto end = directory.find('/', mount + 2);; end = directory.find('/', end + 1)) {
        const std::string prefix(directory.substr(0, end));
        if (::mkdir(prefix.c_str(), 0777) != 0) {
            if (errno != EEXIST) return false;
            struct stat entry{};
            if (::stat(prefix.c_str(), &entry) != 0 || !S_ISDIR(entry.st_mode)) return false;
        }
        if (end == std::string_view::npos) return true;
    }
}

} // namespace nebulox::sd
