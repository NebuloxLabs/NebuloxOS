#pragma once
#include "mod_package.hpp"

#include <atomic>
#include <optional>

namespace mod_manager {

struct Game {
    std::uint64_t title = 0;
    std::string name;
    std::string version;
};

enum class State { Enabled, Disabled, Removed, Conflict };
enum class Source { Sd, GameBanana, GitHub, Manual };
enum class Operation { Search, Import, Download, Inspect, Install, Toggle, Remove, Purge, Restore };

struct Item {
    std::string id, name, detail, path, url, author, version, build, sourcePage;
    std::uint64_t size = 0;
    Source source = Source::Sd;
    State state = State::Disabled;
    bool managed = false;
    bool experimental = true;
    std::optional<mod_package::Kind> kind;
    std::string archiveMd5, modName;
};
struct File {
    std::string path, hash;
    std::uint64_t size = 0;
    bool operator==(const File&) const = default;
};
struct Plan {
    Item package;
    std::vector<File> files;
    std::uint64_t size = 0;
    std::string patchset;
    std::string installedIdentity;
    std::string build;
    bool titleExplicit = false;
    std::string archiveFormat, documentedVersion;
    std::string installTarget;
    std::string conflict;
    std::uint64_t archiveSize = 0;
};
struct Request {
    Operation operation;
    Game game;
    Item item{};
    std::optional<Plan> plan{};
    bool confirmed = false;
};
enum class Phase { Search, Import, FindFiles, Download, SaveDownload, Inspect, Apply };

// The background worker publishes download bytes and phase for the render thread.
struct Progress {
    std::atomic<Phase> phase{Phase::Search};
    std::atomic<std::uint64_t> downloaded{0};

    void resetFor(const Request& request);
};

struct Reply {
    std::vector<Item> items{};
    std::optional<Plan> plan{};
    std::string message;
    bool changed = false;
};

std::vector<Item> installed(Game game, std::string_view sdRoot);
Reply run(const Request& request, const std::atomic_bool& cancel, Progress& progress);
Reply search(Game game, const std::atomic_bool& cancel);
Reply download(const Request& request, std::string_view directory, const std::atomic_bool& cancel,
               Progress& progress);

} // namespace mod_manager
