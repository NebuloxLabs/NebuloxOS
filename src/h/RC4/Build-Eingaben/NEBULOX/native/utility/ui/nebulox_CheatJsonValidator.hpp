#pragma once

// NEBULOX_20W2E4_JSON_VALIDATOR
// Strict read-only validation for legacy cheat JSON.
// Does not activate cheats or write files.

#include "nebulox_CheatMerge.hpp"
#include <json-c/json.h>
#include <string>

namespace nebulox {
namespace cheatscan {

inline bool ValidateCheatJson(const std::string &data) {
    if(data.empty() || data.size() > 1024 * 1024)
        return false;

    json_tokener *tok = json_tokener_new();
    if(!tok)
        return false;

    json_object *root = json_tokener_parse_ex(
        tok, data.data(), static_cast<int>(data.size())
    );

    bool valid =
        json_tokener_get_error(tok) == json_tokener_success &&
        root != nullptr &&
        json_object_is_type(root, json_type_object);

    unsigned build_count = 0;
    unsigned cheat_count = 0;

    if(valid) {
        json_object_object_foreach(root, build_key, build_obj) {
            // NEBULOX_8E1K_ATTRIBUTION: recognized metadata is not a build.
            // Require an object with string values; reject malformed metadata.
            if(std::string(build_key) == "attribution") {
                if(!json_object_is_type(build_obj, json_type_object)) {
                    valid = false;
                    break;
                }
                json_object_object_foreach(build_obj, source_name, source_value) {
                    if(!source_name || !*source_name ||
                       !json_object_is_type(source_value, json_type_string)) {
                        valid = false;
                        break;
                    }
                }
                if(!valid) break;
                continue;
            }
            if(!ValidBuildId(build_key) ||
               !json_object_is_type(build_obj, json_type_object)) {
                valid = false;
                break;
            }

            if(++build_count > 128) {
                valid = false;
                break;
            }

            unsigned per_build = 0;

            json_object_object_foreach(
                build_obj, cheat_key, cheat_value
            ) {
                if(!json_object_is_type(
                    cheat_value, json_type_string
                )) {
                    valid = false;
                    break;
                }

                const char *code =
                    json_object_get_string(cheat_value);

                const std::string name(cheat_key);

                if(!code || name.empty() ||
                   name.size() > 160 ||
                   std::string(code).empty() ||
                   std::string(code).size() > 65536 ||
                   ++per_build > 512) {
                    valid = false;
                    break;
                }

                ++cheat_count;
            }

            if(!valid || per_build == 0) {
                valid = false;
                break;
            }
        }
    }

    if(root)
        json_object_put(root);

    json_tokener_free(tok);

    return valid && build_count > 0 && cheat_count > 0;
}

} // namespace cheatscan
} // namespace nebulox
