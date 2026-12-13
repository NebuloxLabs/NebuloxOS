#pragma once

#include "home_update_format.hpp"
#include "support_install_files.hpp"

#include <atomic>
#include <string>

namespace home_update {

inline constexpr bool OnlineInstallEnabled = false;
inline constexpr char Repository[] = "NebuloxLabs/NebuloxOS";
inline constexpr char LocalFile[] = "sdmc:/NEBULOX/updates/NEBULOX-UPDATE.nbxu";

enum class Status { Ready, Installed, Current, Network, Untrusted, Environment, NoPublicRelease, Missing, Incompatible, Storage, RolledBack, Recovery, RecoveryBackend, SignatureInvalid, PayloadInvalid, VersionOnly, OnlineDisabled };
struct Report {
    Status status;
    std::optional<Offer> offer{};
    std::string file{};
    std::string releaseUrl{};
    std::size_t downloadBytes = 0;
    support_install::CommitResult storage{};
    std::string checkedGitHubVersion{};
};

// Identify the bundled PYRØ release by the exact hashes of both images.
struct ResourceState {
    std::string version;
    bool recovery = false;
};
ResourceState installedResources();

std::string cachedGitHubVersion();
Report latest();
Report download(const Report& offer, std::atomic_uint& percent);
Report check(const std::string& file);
Report install(const Report& approved, std::atomic_uint& percent);
bool deleteDownload(const Report& approved);
const home_recovery::Report& recoveryAtStartup();
const home_recovery::Report& currentBootRecovery();
bool canConfirmRecoveryBoot();
bool confirmRecoveryBoot();

} // namespace home_update
