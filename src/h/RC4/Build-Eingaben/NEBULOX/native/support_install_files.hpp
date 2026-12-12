#pragma once

#include "support_install_plan.hpp"

#include <cstdint>
#include <atomic>
#include <string>
#include <vector>

namespace support_install {

enum class CommitStatus { Installed, AlreadyPresent, Failed, RolledBack, RecoveryRequired };

struct InstallFailure {
    const char* phase = nullptr;
    const char* operation = nullptr;
    std::uint32_t result = 0;
    std::string path;
    const char* code = nullptr;
};

struct CommitResult {
    CommitStatus status = CommitStatus::Failed;
    std::string backupDir;
    bool backupVerified = false;
    InstallFailure failure;
    InstallFailure recoveryFailure;
};

// Entries must be a verified package plan. No target is written before a
// recoverable backup, ordered manifest and staging copy have been flushed.
CommitResult installFiles(Module module, const std::vector<Entry>& entries, std::atomic_uint* progress = nullptr);

} // namespace support_install
