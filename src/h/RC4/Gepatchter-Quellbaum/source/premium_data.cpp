#include "album_location.hpp"
#include "sd_paths.hpp"
#include "premium_data.hpp"
#include "home_update_format.hpp"
#include "home_music.hpp"
#include "support_download.hpp"
#include "premium_format.hpp"
#include "video_capture.hpp"

#include <SDL_image.h>
#include <switch.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <sys/stat.h>
#include <sys/statvfs.h>

namespace premium {
namespace {
using Stream = std::unique_ptr<FILE, decltype(&fclose)>;

std::string lower(std::string text) {
    for (char& c : text)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}

bool seek(FILE* file, std::uint64_t offset) {
    return offset <= INT64_MAX && fseeko(file, static_cast<off_t>(offset), SEEK_SET) == 0;
}

void walk(const std::string& path, int depth, size_t& budget,
          std::vector<File>& found, std::string_view extension, std::string_view other = {}) {
    if (depth < 0 || budget == 0 || found.size() >= 160) return;
    bool available = false;
    auto entries = listFiles(path, available);
    if (!other.empty()) std::reverse(entries.begin(), entries.end());
    for (const auto& item : entries) {
        if (budget == 0 || found.size() >= 160) break;
        --budget;
        if (item.folder) walk(item.path, depth - 1, budget, found, extension, other);
        else {
            const auto filename = lower(item.name);
            if (filename.ends_with(extension) || (!other.empty() && filename.ends_with(other))) found.push_back(item);
        }
    }
}

std::optional<App> inspect(const File& entry) {
    Stream file(fopen(entry.path.c_str(), "rb"), fclose);
    std::array<std::uint8_t, 32> bytes{};
    if (!file || fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()) return {};
    const auto end = nroEnd(bytes, entry.size);
    if (!end) return {};
    App app;
    app.path = entry.path;
    app.name = entry.name.substr(0, entry.name.size() - 4);
    std::array<std::uint8_t, 56> assets{};
    if (!seek(file.get(), *end) || fread(assets.data(), 1, assets.size(), file.get()) != assets.size()) return app;
    const auto data = appAssets(assets, *end, entry.size);
    if (!data) return app;
    app.iconOffset = data->iconOffset;
    app.iconSize = data->iconSize;
    if (data->nacpSize == sizeof(NacpStruct) && seek(file.get(), data->nacpOffset)) {
        NacpStruct nacp{};
        if (fread(&nacp, 1, sizeof(nacp), file.get()) == sizeof(nacp)) {
            NacpLanguageEntry* language = nullptr;
            if (R_FAILED(nacpGetLanguageEntry(&nacp, &language)) || !language) {
                for (auto& candidate : nacp.lang)
                    if (candidate.name[0]) { language = &candidate; break; }
            }
            if (language) {
                app.name.assign(language->name, strnlen(language->name, sizeof(language->name)));
                app.author.assign(language->author, strnlen(language->author, sizeof(language->author)));
            }
            app.version.assign(nacp.display_version, strnlen(nacp.display_version, sizeof(nacp.display_version)));
        }
    }
    return app;
}
} // namespace

Preferences loadPreferences() {
    Preferences settings;
    const auto& paths = nebulox::sd::layout();
    Stream file(nullptr, fclose);
    int theme, motion, reflections, analog, custom, transparency, intensity, rounding, shadows, quick;
    bool settingsMissing = true;
    for (const auto* path : {paths.settings, paths.settingsBackup}) {
        file.reset(fopen(path, "r"));
        if (file || errno != ENOENT) settingsMissing = false;
        if (file && fscanf(file.get(), "NBLX1 %3d %3d %3d %3d %3d %3d %3d %3d %3d %3d", &theme, &motion,
                          &reflections, &analog, &custom, &transparency, &intensity, &rounding, &shadows, &quick) == 10)
            break;
        file.reset();
    }
    if (!file) {
        if (!settingsMissing) return settings;
        file.reset(fopen(paths.settingsPending, "r"));
        if (file || errno != ENOENT) return settings;
        const auto soundtrack = std::string(home_music::Directory) + '/' + home_music::OriginalSoundtrack;
        file.reset(fopen(soundtrack.c_str(), "rb"));
        if (file && home_music::inspect(file.get())) {
            settings.musicTrack = home_music::OriginalSoundtrack;
            settings.musicEnabled = true;
        }
        return settings;
    }
    settings = {std::clamp(theme, 0, 4), motion == 1, reflections == 1, analog == 1, custom == 1,
                std::clamp(transparency, 50, 100), std::clamp(intensity, 50, 150),
                std::clamp(rounding, 0, 20), std::clamp(shadows, 0, 100), std::clamp(quick, 0, 1), {}};
    char path[768]{};
    if (fgets(path, sizeof(path), file.get()) && fgets(path, sizeof(path), file.get())) {
        const std::string value(path, strcspn(path, "\r\n"));
        if (value.starts_with("sdmc:/") && value.find("/../") == std::string::npos) settings.backgroundPath = value;
    }
    int glass, sweep, pulse, level;
    if (fscanf(file.get(), "GLASS2 %1d %1d %1d %1d", &glass, &sweep, &pulse, &level) == 4) {
        settings.glassEffects = glass == 1;
        settings.coverSweep = sweep == 1;
        settings.shortcutPulse = pulse == 1;
        settings.effectLevel = std::clamp(level, 0, 2);
        int savedLanguage = 0;
        if (fscanf(file.get(), " LANG1 %3d", &savedLanguage) == 1) {
            settings.language = localization::fromPreference(savedLanguage);
            int music, volume;
            if (fscanf(file.get(), " MUSIC1 %1d %3d", &music, &volume) == 2 &&
                fgets(path, sizeof(path), file.get()) &&
                fgets(path, sizeof(path), file.get())) {
                const auto track = std::string(path, strcspn(path, "\r\n"));
                if (home_music::trackName(track)) {
                    settings.musicTrack = track;
                    settings.musicEnabled = music == 1;
                }
                settings.musicVolume = std::clamp(volume, 0, 100);
                if (fgets(path, sizeof(path), file.get())) {
                    const std::string repoLine(path, strcspn(path, "\r\n"));
                    if (repoLine.starts_with("REPO1 ") && support_download::validRepository(repoLine.substr(6)))
                        settings.releaseRepo = repoLine.substr(6);
                }
                if (fgets(path, sizeof(path), file.get())) {
                    const std::string wifiLine(path, strcspn(path, "\r\n"));
                    if (wifiLine.starts_with("WIFI1 ") && wifiLine.size() == 38 &&
                        wifiLine.find_first_not_of("0123456789abcdef", 6) == std::string::npos)
                        settings.wifiProfile = wifiLine.substr(6);
                }
                int automatic = 1;
                char dismissed[18]{};
                if (fscanf(file.get(), " UPDATES1 %1d %17s", &automatic, dismissed) == 2 &&
                    (automatic == 0 || automatic == 1)) {
                    settings.autoUpdate = automatic == 1;
                    if (home_update::version(dismissed)) settings.dismissedUpdate = dismissed;
                    if (fgets(path, sizeof(path), file.get()) && fgets(path, sizeof(path), file.get()))
                        settings.libraryView = glass_grid::decode(std::string_view(path, strcspn(path, "\r\n")));
                }
            }
        }
    }
    return settings;
}

bool savePreferences(const Preferences& s) {
    const auto& paths = nebulox::sd::layout();
    if (!nebulox::sd::ensureDirectory(paths.config)) return false;
    FILE* file = fopen(paths.settingsPending, "w");
    if (!file) return false;
    const bool wrote = fprintf(file, "NBLX1 %d %d %d %d %d %d %d %d %d %d\n%s\nGLASS2 %d %d %d %d\nLANG1 %d\nMUSIC1 %d %d\n%s\nREPO1 %s\nWIFI1 %s\nUPDATES1 %d %s\nVIEW1 %d %d\n",
        s.theme, s.motion, s.reflections, s.analog, s.customBackground, s.transparency, s.intensity, s.rounding,
        s.shadows, s.quickKey, s.backgroundPath.c_str(), s.glassEffects, s.coverSweep, s.shortcutPulse, s.effectLevel,
        static_cast<int>(s.language), s.musicEnabled, s.musicVolume, s.musicTrack.c_str(),
        s.releaseRepo.c_str(), s.wifiProfile.c_str(), s.autoUpdate,
        s.dismissedUpdate.empty() ? "-" : s.dismissedUpdate.c_str(),
        s.libraryView.enabled, s.libraryView.columns) > 0;
    const bool closed = fclose(file) == 0;
    if (!wrote || !closed) return false;
    if (rename(paths.settingsPending, paths.settings) == 0) return true;
    if (errno != EEXIST) return false;
    if (remove(paths.settingsBackup) != 0 && errno != ENOENT) return false;
    if (rename(paths.settings, paths.settingsBackup) != 0) return false;
    if (rename(paths.settingsPending, paths.settings) == 0) return true;
    rename(paths.settingsBackup, paths.settings);
    return false;
}

SDL_Color accent(int theme) {
    constexpr SDL_Color colors[]{{79, 230, 255, 255}, {111, 195, 215, 255}, {218, 251, 255, 255},
                                 {195, 154, 255, 255}, {255, 118, 132, 255}};
    return colors[std::clamp(theme, 0, 4)];
}

std::vector<File> listFiles(const std::string& path, bool& available) {
    std::vector<File> entries;
    DIR* dir = opendir(path.c_str());
    available = dir != nullptr;
    if (!dir) return entries;
    for (int count = 0; count < 192; ++count) {
        const auto* item = readdir(dir);
        if (!item) break;
        const std::string name = item->d_name;
        if (name == "." || name == "..") continue;
        const std::string full = path + (path.ends_with("/") ? "" : "/") + name;
        struct stat info{};
        if (stat(full.c_str(), &info) != 0 || (!S_ISREG(info.st_mode) && !S_ISDIR(info.st_mode))) continue;
        const bool folder = S_ISDIR(info.st_mode);
        const auto filename = lower(name);
        entries.push_back({name, full, folder, static_cast<std::uint64_t>(std::max<off_t>(0, info.st_size)),
                           !folder && (filename.ends_with(".mp4") || filename.ends_with(".avi"))});
    }
    closedir(dir);
    std::sort(entries.begin(), entries.end(), [](const File& a, const File& b) {
        return a.folder == b.folder ? a.name < b.name : a.folder > b.folder;
    });
    return entries;
}

std::vector<App> scanApps(bool& available) {
    DIR* dir = opendir("sdmc:/switch");
    available = dir != nullptr;
    if (!dir) return {};
    closedir(dir);
    size_t budget = 480;
    std::vector<File> files;
    walk("sdmc:/switch", 3, budget, files, ".nro");
    std::vector<App> apps;
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.path < b.path; });
    files.erase(std::unique(files.begin(), files.end(),
                           [](const File& a, const File& b) { return a.path == b.path; }), files.end());
    for (const auto& file : files) if (auto app = inspect(file)) apps.push_back(std::move(*app));
    std::sort(apps.begin(), apps.end(), [](const App& a, const App& b) {
        return a.name == b.name ? a.path < b.path : a.name < b.name;
    });
    return apps;
}

SDL_Texture* appIcon(SDL_Renderer* renderer, const App& app) {
    if (!app.iconSize || app.iconSize > 512 * 1024) return nullptr;
    Stream file(fopen(app.path.c_str(), "rb"), fclose);
    if (!file || !seek(file.get(), app.iconOffset)) return nullptr;
    std::vector<std::uint8_t> bytes(app.iconSize);
    if (fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()) return nullptr;
    SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
    if (!rw) return nullptr;
    SDL_Surface* surface = IMG_Load_RW(rw, 1);
    if (!surface) return nullptr;
    SDL_Texture* texture = nullptr;
    if (surface->w > 0 && surface->h > 0 && surface->w <= 512 && surface->h <= 512)
        texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return texture;
}

SDL_Texture* localImage(SDL_Renderer* renderer, const std::string& path, int maxEdge) {
    struct stat info{};
    if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
        info.st_size > 8 * 1024 * 1024) return nullptr;
    SDL_Surface* image = IMG_Load(path.c_str());
    if (!image) return nullptr;
    SDL_Texture* texture = nullptr;
    if (image->w > 0 && image->h > 0 && image->w <= 2048 && image->h <= 2048) {
        const int size = std::max(image->w, image->h);
        if (size <= maxEdge) texture = SDL_CreateTextureFromSurface(renderer, image);
        else {
            const int w = std::max(1, image->w * maxEdge / size);
            const int h = std::max(1, image->h * maxEdge / size);
            SDL_Surface* small = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
            if (small) {
                SDL_SetSurfaceBlendMode(image, SDL_BLENDMODE_NONE);
                if (SDL_BlitScaled(image, nullptr, small, nullptr) == 0)
                    texture = SDL_CreateTextureFromSurface(renderer, small);
                SDL_FreeSurface(small);
            }
        }
    }
    SDL_FreeSurface(image);
    return texture;
}

std::vector<File> scanAlbum(bool& available) {
    auto recordings = listFiles(nebulox::sd::layout().videos, available);
    std::erase_if(recordings, [](const File& item) { return !item.video; });
    std::reverse(recordings.begin(), recordings.end());
    u64 mmc = 0;
    if (R_FAILED(splInitialize())) return recordings;
    const auto mmcResult = splGetConfig(static_cast<SplConfigItem>(65007), &mmc);
    splExit();
    if (R_FAILED(mmcResult) || mmc > 1) return recordings;

    std::string album = "sdmc:/Nintendo/Album";
    if (mmc == 1) {
        Stream config(std::fopen("sdmc:/emuMMC/emummc.ini", "rb"), std::fclose);
        if (!config) return recordings;
        std::array<char, 4096> text{};
        const auto size = std::fread(text.data(), 1, text.size(), config.get());
        if (size == text.size() || std::ferror(config.get())) return recordings;
        album = album_location::emuAlbum({text.data(), size});
        if (album.empty()) return recordings;
    }

    DIR* dir = opendir(album.c_str());
    if (!dir) return recordings;
    closedir(dir);
    available = true;
    size_t budget = 640;
    std::vector<File> system;
    walk(album, 4, budget, system, ".jpg", ".mp4");
    for (auto& file : system) recordings.push_back(std::move(file));
    return recordings;
}

std::string storageSize(std::uint64_t bytes) {
    char value[32]{};
    if (bytes >= (1ull << 30)) std::snprintf(value, sizeof(value), "%.1f GiB", bytes / 1073741824.0);
    else if (bytes >= (1ull << 20)) std::snprintf(value, sizeof(value), "%.1f MiB", bytes / 1048576.0);
    else std::snprintf(value, sizeof(value), "%.1f KiB", bytes / 1024.0);
    return value;
}

Metrics sample(bool extended) {
    Metrics values;
    if (R_SUCCEEDED(psmInitialize())) {
        u32 level = 0;
        if (R_SUCCEEDED(psmGetBatteryChargePercentage(&level)) && level <= 100) values.battery = level;
        PsmChargerType charger{};
        if (R_SUCCEEDED(psmGetChargerType(&charger))) values.charger = charger;
        psmExit();
    }
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        NifmInternetConnectionType type{};
        NifmInternetConnectionStatus status{};
        u32 strength = 0;
        if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status))) {
            if (status == NifmInternetConnectionStatus_Connected) {
                values.network = type == NifmInternetConnectionType_WiFi ? "WLAN" : "LAN";
                u32 ip = 0;
                if (R_SUCCEEDED(nifmGetCurrentIpAddress(&ip)))
                    values.ip = std::to_string(ip & 255) + "." + std::to_string((ip >> 8) & 255) +
                        "." + std::to_string((ip >> 16) & 255) + "." + std::to_string(ip >> 24);
            } else values.network = "Nicht verbunden";
        }
        nifmExit();
    }
    if (!extended) return values;
    struct statvfs sd{};
    if (statvfs("sdmc:/", &sd) == 0) {
        values.sdTotal = static_cast<std::uint64_t>(sd.f_blocks) * sd.f_frsize;
        values.sdFree = static_cast<std::uint64_t>(sd.f_bavail) * sd.f_frsize;
    }
    if (hosversionAtLeast(8, 0, 0) && R_SUCCEEDED(clkrstInitialize())) {
        constexpr PcvModuleId devices[]{PcvModuleId_CpuBus, PcvModuleId_GPU, PcvModuleId_EMC};
        u32* destinations[]{&values.cpu, &values.gpu, &values.ram};
        for (size_t i = 0; i < 3; ++i) {
            ClkrstSession session{};
            if (R_SUCCEEDED(clkrstOpenSession(&session, devices[i], 3))) {
                clkrstGetClockRate(&session, destinations[i]);
                clkrstCloseSession(&session);
            }
        }
        clkrstExit();
    }
    return values;
}
} // namespace premium
