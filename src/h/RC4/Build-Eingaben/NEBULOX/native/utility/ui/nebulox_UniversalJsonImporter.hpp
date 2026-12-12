#pragma once

// NEBULØX FUNCTION-14G.20T2
// Shared read-only JSON cheat importer.

#include "nebulox_CheatMerge.hpp"
#include <json-c/json.h>
#include <string>

namespace nebulox {
namespace cheatscan {

template<typename BuildVector>
inline unsigned ImportCheatJson(
    const std::string &data,
    BuildVector &builds
) {
    if(data.empty() || data.size() > 1024 * 1024)
        return 0;

    json_tokener *tok = json_tokener_new();
    if(!tok)
        return 0;

    json_object *root = json_tokener_parse_ex(
        tok, data.data(), static_cast<int>(data.size())
    );

    const bool valid =
        json_tokener_get_error(tok) == json_tokener_success &&
        root != nullptr &&
        json_object_is_type(root, json_type_object);

    unsigned added = 0;

    if(valid) {
        json_object_object_foreach(root, build_key, build_obj) {
            const std::string bid(build_key);
            // NEBULOX_8E1K_ATTRIBUTION: metadata is not a cheat build.
            // The caller validates metadata structure before import.
            if(bid == "attribution")
                continue;

            if(!ValidBuildId(bid) ||
               !json_object_is_type(build_obj, json_type_object))
                continue;

            json_object_object_foreach(
                build_obj, cheat_key, cheat_value
            ) {
                if(!json_object_is_type(
                    cheat_value, json_type_string
                ))
                    continue;

                const char *code =
                    json_object_get_string(cheat_value);

                if(code && MergeCheat(
                    builds, bid, cheat_key, code
                ))
                    ++added;
            }
        }
    }

    if(root)
        json_object_put(root);

    json_tokener_free(tok);
    return added;
}


// NEBULOX_20W2E7C1_JSON_MERGE_STATUS
// Read-only detailed JSON import.
// Does not write to SD or activate cheats.

struct JsonImportStats {
    unsigned added = 0;
    unsigned duplicates = 0;
    unsigned rejected = 0;
    bool valid = false;
};

template<typename BuildVector>
inline JsonImportStats ImportCheatJsonDetailed(
    const std::string &data,
    BuildVector &builds
) {
    JsonImportStats stats;

    if(data.empty() || data.size() > 1024 * 1024)
        return stats;

    json_tokener *tok = json_tokener_new();

    if(!tok)
        return stats;

    json_object *root = json_tokener_parse_ex(
        tok, data.data(), static_cast<int>(data.size())
    );

    stats.valid =
        json_tokener_get_error(tok) == json_tokener_success &&
        root != nullptr &&
        json_object_is_type(root, json_type_object);

    if(stats.valid) {
        json_object_object_foreach(root, build_key, build_obj) {
            const std::string bid(build_key);
            // NEBULOX_8E1K_ATTRIBUTION: metadata is not a cheat build.
            // The caller validates metadata structure before import.
            if(bid == "attribution")
                continue;

            if(!ValidBuildId(bid) ||
               !json_object_is_type(build_obj, json_type_object)) {
                ++stats.rejected;
                continue;
            }

            json_object_object_foreach(
                build_obj, cheat_key, cheat_value
            ) {
                if(!json_object_is_type(
                    cheat_value, json_type_string
                )) {
                    ++stats.rejected;
                    continue;
                }

                const char *code =
                    json_object_get_string(cheat_value);

                if(!code) {
                    ++stats.rejected;
                    continue;
                }

                const auto status = MergeCheatDetailed(
                    builds, bid, cheat_key, code
                );

                switch(status) {
                    case MergeStatus::Added:
                        ++stats.added;
                        break;

                    case MergeStatus::Duplicate:
                        ++stats.duplicates;
                        break;

                    case MergeStatus::Invalid:
                    case MergeStatus::CapacityReached:
                        ++stats.rejected;
                        break;
                }
            }
        }
    }

    if(root)
        json_object_put(root);

    json_tokener_free(tok);
    return stats;
}

} // namespace cheatscan
} // namespace nebulox
