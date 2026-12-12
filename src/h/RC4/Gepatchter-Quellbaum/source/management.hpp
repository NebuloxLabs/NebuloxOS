#pragma once

#include "game_data.hpp"
#include "mod_manager.hpp"
#include "shared_cheats.hpp"
#include "storage_center.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace management {
inline constexpr std::size_t MaxInstalledContents = 2048;
enum class Section { Overview, Cheats, Updates, Saves, Contents, Mods, Storage };

struct InstalledContent {
    std::uint64_t id;
    std::uint32_t version;
    std::uint8_t type;
    std::uint8_t storage;
};

struct RemovalRequest {
    std::uint64_t application;
    std::optional<InstalledContent> content;
};

struct RemovalResult {
    std::string message;
    std::uint32_t result = 0;
    bool changed = false;
};

struct Entry {
    std::string title;
    std::string detail;
    std::optional<InstalledContent> installed = {};
    std::optional<SaveKey> save = {};
    SaveBackups backups = {};
    std::optional<ModEntry> mod = {};
    std::optional<mod_manager::Item> package = {};
    std::uint64_t saveBytes = 0;
};

struct ContentSummary {
    std::optional<std::uint32_t> update;
    unsigned dlc = 0;
};

struct StartStatus {
    std::optional<unsigned> liveCheats;
    std::optional<unsigned> startupCheats;
    std::optional<unsigned> enabledMods;
};

struct Report {
    std::string message;
    std::vector<Entry> entries;
    bool limited = false;
    bool canRemoveGame = false;
    std::optional<ContentSummary> content;
    std::optional<shared_cheats::View> cheatView;
    std::string cheatNotice;
    std::optional<StartStatus> startStatus;
    std::optional<storage_center::Snapshot> storage;
};

const char* title(Section section);
const char* unavailable(Section section);
Report cheats(std::uint64_t application);
Report updates(std::uint64_t application, const std::string& displayVersion, std::string_view sdRoot = "sdmc:");
Report saves(std::uint64_t application);
Report contents(std::uint64_t application);
Report overview(std::uint64_t application);
bool removable(const InstalledContent& content);
RemovalResult removeInstalledContent(const RemovalRequest& request);
RemovalResult removeStorageContents(const storage_center::Request& request);
Report mods(std::uint64_t application, std::string_view sdRoot = "sdmc:");
} // namespace management
