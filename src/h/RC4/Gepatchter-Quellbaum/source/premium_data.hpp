#pragma once

#include "localization.hpp"
#include "glass_grid.hpp"

#include <SDL.h>
#include <cstdint>
#include <string>
#include <vector>

namespace premium {
inline constexpr const char* Unavailable = "Noch nicht verfügbar";
inline constexpr const char* ThemeNames[]{"NEBULØX", "Dunkel", "Hell", "Lila", "Rot"};

struct Preferences {
    int theme = 0;
    bool motion = true;
    bool reflections = true;
    bool analog = true;
    bool customBackground = false;
    int transparency = 80;
    int intensity = 100;
    int rounding = 12;
    int shadows = 100;
    int quickKey = 0;
    std::string backgroundPath;
    bool glassEffects = true;
    bool coverSweep = true;
    bool shortcutPulse = true;
    int effectLevel = 1;
    localization::Language language = localization::Language::German;
    bool musicEnabled = false;
    int musicVolume = 30;
    std::string musicTrack{};
    std::string releaseRepo{};
    std::string wifiProfile{};
    bool autoUpdate = true;
    std::string dismissedUpdate{};
    glass_grid::Options libraryView{};
};

Preferences loadPreferences();
bool savePreferences(const Preferences& settings);
SDL_Color accent(int theme);

struct App {
    std::string path;
    std::string name;
    std::string author;
    std::string version;
    std::uint64_t iconOffset = 0;
    std::uint64_t iconSize = 0;
};

struct File {
    std::string name;
    std::string path;
    bool folder = false;
    std::uint64_t size = 0;
    bool video = false;
};

std::vector<File> listFiles(const std::string& path, bool& available);
std::vector<App> scanApps(bool& available);
SDL_Texture* appIcon(SDL_Renderer* renderer, const App& app);
SDL_Texture* localImage(SDL_Renderer* renderer, const std::string& path, int maxEdge = 2048);
std::vector<File> scanAlbum(bool& available);
std::string storageSize(std::uint64_t bytes);

struct Metrics {
    int battery = -1;
    int charger = -1;
    std::string network = "Unbekannt";
    std::string ip;
    std::uint64_t sdTotal = 0;
    std::uint64_t sdFree = 0;
    std::uint32_t cpu = 0;
    std::uint32_t gpu = 0;
    std::uint32_t ram = 0;
};
Metrics sample(bool extended);
} // namespace premium
