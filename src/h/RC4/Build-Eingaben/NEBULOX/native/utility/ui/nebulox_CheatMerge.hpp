#pragma once

// NEBULØX FUNCTION-14G.20M
// Read-only cheat database merge helper.
// No Atmosphere writes and no cheat activation.

#include <algorithm>
#include <cctype>
#include <string>
#include <type_traits>
#include <vector>

namespace nebulox {
namespace cheatscan {

inline std::string NormalizeBuildId(std::string id) {
    for(char &c : id) {
        c = static_cast<char>(
            std::toupper(static_cast<unsigned char>(c))
        );
    }
    return id;
}

inline bool ValidBuildId(const std::string &id) {
    if(id.size() != 16)
        return false;

    for(char c : id) {
        if(!std::isxdigit(static_cast<unsigned char>(c)))
            return false;
    }

    return true;
}

// Works with NEBULØX BuildCheats and CheatCode structures.
template<typename BuildVector>
inline bool MergeCheat(
    BuildVector &builds,
    const std::string &raw_build_id,
    const std::string &name,
    const std::string &code
) {
    const std::string build_id = NormalizeBuildId(raw_build_id);

    if(!ValidBuildId(build_id) ||
       name.empty() ||
       name.size() > 160 ||
       code.empty() ||
       code.size() > 65536) {
        return false;
    }

    auto build = std::find_if(
        builds.begin(),
        builds.end(),
        [&](const auto &entry) {
            return NormalizeBuildId(entry.build_id) == build_id;
        }
    );

    if(build == builds.end()) {
        if(builds.size() >= 128)
            return false;

        using BuildType = typename BuildVector::value_type;

        builds.push_back(BuildType{
            build_id,
            {},
            {}
        });

        build = builds.end() - 1;
    }

    for(const auto &existing : build->codes) {
        if(existing.name == name &&
           existing.code == code) {
            return false;
        }
    }

    if(build->codes.size() >= 512 ||
       build->names.size() >= 512) {
        return false;
    }

    build->names.push_back(name);

    using CodeType =
        typename std::remove_reference<
            decltype(build->codes)
        >::type::value_type;

    build->codes.push_back(CodeType{
        name,
        code
    });

    return true;
}


// NEBULOX_20W2E6_MERGE_STATUS
// Detailed result for future completeness accounting.
// The existing MergeCheat API remains unchanged.

enum class MergeStatus {
    Added,
    Duplicate,
    Invalid,
    CapacityReached
};

template<typename BuildVector>
inline MergeStatus MergeCheatDetailed(
    BuildVector &builds,
    const std::string &raw_build_id,
    const std::string &name,
    const std::string &code
) {
    const std::string build_id =
        NormalizeBuildId(raw_build_id);

    if(!ValidBuildId(build_id) ||
       name.empty() ||
       name.size() > 160 ||
       code.empty() ||
       code.size() > 65536) {
        return MergeStatus::Invalid;
    }

    auto build = std::find_if(
        builds.begin(),
        builds.end(),
        [&](const auto &entry) {
            return NormalizeBuildId(entry.build_id) == build_id;
        }
    );

    if(build == builds.end()) {
        if(builds.size() >= 128)
            return MergeStatus::CapacityReached;
    }
    else {
        for(const auto &existing : build->codes) {
            if(existing.name == name &&
               existing.code == code) {
                return MergeStatus::Duplicate;
            }
        }

        if(build->codes.size() >= 512 ||
           build->names.size() >= 512) {
            return MergeStatus::CapacityReached;
        }
    }

    if(MergeCheat(builds, build_id, name, code))
        return MergeStatus::Added;

    // Fail closed if the underlying merge rejects unexpectedly.
    return MergeStatus::Invalid;
}

} // namespace cheatscan
} // namespace nebulox
