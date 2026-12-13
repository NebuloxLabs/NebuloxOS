#pragma once

#include "support_install_plan.hpp"
#include "home_recovery_core.hpp"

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

// The HOME caller authenticates the package before entering this platform adapter.
home_recovery::Report installHome(std::span<const std::uint8_t> home, std::span<const std::uint8_t> signedHeader,
                                  std::string_view basis, std::string_view target,
                                  const home_recovery::Digest& npdm, const home_recovery::Digest& romfs);
home_recovery::Report inspectHomeRecovery();
home_recovery::Report startHomeRecovery();
home_recovery::Report confirmHomeRecovery(std::string_view trial);

} // namespace support_install
