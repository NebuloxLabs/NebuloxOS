#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace shared_cheats {

struct Entry {
    std::string name;
    std::string code;
    std::string build;
    std::uint32_t liveId = 0;
    std::optional<bool> liveEnabled;
    std::optional<bool> savedEnabled;
    std::string source;
    std::optional<bool> startupEnabled;
    bool startupWritable = false;
};

struct View {
    std::uint64_t title = 0;
    std::uint64_t process = 0;
    std::string build;
    std::string message;
    std::vector<Entry> entries;
    bool limited = false;
    bool settingsWritable = false;
    bool buildFromLoader = false;
    std::uint64_t loaderProcess = 0;
    bool installedTxt = false;
    bool installReady = false;
    std::uint64_t installCloseProcess = 0;
    std::optional<unsigned> liveEnabledCount;
    const char* emptyMessage = nullptr;
};

struct Change {
    std::uint64_t title = 0;
    std::uint64_t process = 0;
    Entry entry;
    bool enabled = false;
};

enum class Operation { Online, InspectSd, Save, Install, Startup, DisableAll };

struct Candidate {
    Entry entry;
    bool duplicate = false;
    bool conflict = false;
};

struct Workflow {
    Operation operation = Operation::InspectSd;
    std::uint64_t title = 0;
    std::uint64_t process = 0;
    std::string build;
    std::vector<Candidate> candidates;
    bool confirmed = false;
    bool requiresVerifiedBuild = false;
    bool mergeExisting = false;
    bool enabled = false;
};

struct WorkflowResult {
    Workflow preview;
    std::string message;
    bool success = false;
};

WorkflowResult runWorkflow(const Workflow& request, const std::atomic_bool& cancelled);

std::string runningModuleId(std::uint64_t title);
std::string programContentIdentity(std::uint64_t title);
View load(std::uint64_t title);
std::string apply(const Change& change);

} // namespace shared_cheats
