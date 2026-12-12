#pragma once

#include "support_download.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace support_install {

enum class Module { Clock, Mission, HomeUpdate, PyroResources };
inline constexpr std::string_view MissionControllerProfilesDirectory = "config/MissionControl/controllers";

struct Entry {
    std::string relative;
    std::vector<std::uint8_t> data;
    bool preserveExisting;
    bool activation;
    bool directory = false;
};

enum class PlanStatus { Ready, ArchiveMissing, SourceArchive, VerificationFailed, ContentRejected, StorageError };

struct InstallFailure;
bool missionArchivePresent(const support_download::Asset& asset);
PlanStatus buildPlan(Module module, const support_download::Asset& asset, std::vector<Entry>& plan,
                     InstallFailure* failure = nullptr);

} // namespace support_install
