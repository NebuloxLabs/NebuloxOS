#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace management {
struct SaveKey {
    std::uint64_t id;
    std::uint64_t userLow;
    std::uint64_t userHigh;
};

std::uint32_t deleteSelectedSave(std::uint64_t application, const SaveKey& key);

struct SaveBackups {
    std::string manual;
    std::string safety;
};

enum class ModKind { RomFs, RomFsImage, ExeFs, ExeFsPackage };
enum class ModState { Missing, Enabled, Disabled, Conflict, Unavailable };
struct ModEntry {
    ModKind kind;
    ModState state;
};

enum class DataOperation { Backup, Restore, RestoreSafety, ToggleMod };
struct DataRequest {
    std::uint64_t application;
    DataOperation operation;
    std::optional<SaveKey> save;
    std::optional<ModEntry> mod;
    std::string archive;
};

SaveBackups findSaveBackups(std::uint64_t application, const SaveKey& save);
const char* modName(ModKind kind);
ModState modState(std::uint64_t application, ModKind kind, std::string_view sdRoot = "sdmc:");
std::string changeGameData(const DataRequest& request);
} // namespace management