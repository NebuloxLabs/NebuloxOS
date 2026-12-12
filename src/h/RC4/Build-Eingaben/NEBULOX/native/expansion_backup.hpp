#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace expansion::backup {
enum Scope : unsigned { Settings = 1, Themes = 2, Library = 4, Cheats = 8, Mods = 16, Network = 32 };
inline constexpr unsigned All = Settings | Themes | Library | Cheats | Mods | Network;
inline constexpr unsigned Restorable = All & ~Mods;
inline constexpr std::string_view Directory = "backups/native-home";
struct Entry {
    std::string path;
    std::string checksum;
    std::uint64_t offset{}, size{};
    unsigned scope{};
    bool absent{};
};
struct Manifest {
    std::uint64_t created{};
    std::string identity;
    std::vector<Entry> files;
    unsigned scopes{};
    bool recovery{};
};
enum class Restore { Success, Rejected, BackupFailed, RecoveryRequired };
using Digest = std::array<std::uint8_t, 32>;
Digest digest(std::string_view bytes);
unsigned scope(std::string_view path);
std::vector<std::string> list(const std::string& root);
std::optional<std::string> create(const std::string& root, unsigned scopes, std::uint64_t now);
std::optional<Manifest> inspect(const std::string& root, const std::string& name);
Restore restore(const std::string& root, const std::string& name, std::string_view identity,
                unsigned scopes, std::uint64_t now);
bool pending(const std::string& root);
bool recover(const std::string& root, std::uint64_t now);
} // namespace expansion::backup
