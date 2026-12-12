#include <cerrno>
#pragma once
#include "../../sd_paths.hpp"

// NEBULOX_FUNCTION14G_20W1_DATABASE
// Persistent cheat data storage. Never writes Atmosphere cheats.

#include <fcntl.h>
#include "nebulox_CheatMerge.hpp"
#include <json-c/json.h>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace nebulox {
namespace cheatdb {

static constexpr size_t MaxDatabaseBytes = 16 * 1024 * 1024;

inline bool ValidTitleId(const std::string &id) {
    return cheatscan::ValidBuildId(id);
}

inline std::string DatabasePath(const std::string &title_id) {
    if(!ValidTitleId(title_id))
        return {};
    return std::string(nebulox::sd::CheatDatabase) + "/" +
        cheatscan::NormalizeBuildId(title_id) + ".json";
}

inline bool ReadFile(
    const std::string &path,
    std::string &data
) {
    data.clear();
    struct stat st {};

    if(stat(path.c_str(), &st) != 0 ||
       !S_ISREG(st.st_mode) ||
       st.st_size <= 0 ||
       static_cast<unsigned long long>(st.st_size) >
           MaxDatabaseBytes)
        return false;

    FILE *f = fopen(path.c_str(), "rb");
    if(!f)
        return false;

    data.resize(static_cast<size_t>(st.st_size));
    const size_t read = fread(&data[0], 1, data.size(), f);
    const int close_result = fclose(f);

    if(read != data.size() || close_result != 0) {
        data.clear();
        return false;
    }
    return true;
}

template<typename BuildVector>
inline bool Decode(
    const std::string &data,
    const std::string &title_id,
    BuildVector &output
) {
    if(!ValidTitleId(title_id) ||
       data.empty() ||
       data.size() > MaxDatabaseBytes)
        return false;

    json_tokener *tok = json_tokener_new();
    if(!tok)
        return false;

    json_object *root = json_tokener_parse_ex(
        tok, data.data(), static_cast<int>(data.size())
    );

    const bool parsed =
        json_tokener_get_error(tok) == json_tokener_success &&
        root != nullptr &&
        json_object_is_type(root, json_type_object);

    json_tokener_free(tok);

    if(!parsed) {
        if(root) json_object_put(root);
        return false;
    }

    json_object *schema = nullptr;
    json_object *tid = nullptr;
    json_object *builds = nullptr;

    bool valid =
        json_object_object_get_ex(root, "schema", &schema) &&
        json_object_is_type(schema, json_type_int) &&
        json_object_get_int(schema) == 1 &&
        json_object_object_get_ex(root, "title_id", &tid) &&
        json_object_is_type(tid, json_type_string) &&
        cheatscan::NormalizeBuildId(
            json_object_get_string(tid)
        ) == cheatscan::NormalizeBuildId(title_id) &&
        json_object_object_get_ex(root, "builds", &builds) &&
        json_object_is_type(builds, json_type_array) &&
        json_object_array_length(builds) <= 128;

    BuildVector temp;

    if(valid) {
        const size_t count = json_object_array_length(builds);

        for(size_t i = 0; i < count && valid; ++i) {
            json_object *build =
                json_object_array_get_idx(builds, i);
            json_object *bid = nullptr;
            json_object *codes = nullptr;

            if(!build ||
               !json_object_is_type(build, json_type_object) ||
               !json_object_object_get_ex(build, "build_id", &bid) ||
               !json_object_is_type(bid, json_type_string) ||
               !json_object_object_get_ex(build, "cheats", &codes) ||
               !json_object_is_type(codes, json_type_array) ||
               json_object_array_length(codes) > 512) {
                valid = false;
                break;
            }

            const std::string build_id =
                json_object_get_string(bid);

            if(!cheatscan::ValidBuildId(build_id)) {
                valid = false;
                break;
            }

            const size_t n = json_object_array_length(codes);

            for(size_t j = 0; j < n; ++j) {
                json_object *entry =
                    json_object_array_get_idx(codes, j);
                json_object *name = nullptr;
                json_object *code = nullptr;

                if(!entry ||
                   !json_object_is_type(entry, json_type_object) ||
                   !json_object_object_get_ex(entry, "name", &name) ||
                   !json_object_is_type(name, json_type_string) ||
                   !json_object_object_get_ex(entry, "code", &code) ||
                   !json_object_is_type(code, json_type_string)) {
                    valid = false;
                    break;
                }

                const std::string name_text =
                    json_object_get_string(name);
                const std::string code_text =
                    json_object_get_string(code);

                if(!cheatscan::MergeCheat(
                    temp, build_id, name_text, code_text
                )) {
                    // Duplicate or invalid entry: database must be clean.
                    valid = false;
                    break;
                }
            }
        }
    }

    json_object_put(root);

    if(!valid)
        return false;

    output = std::move(temp);
    return true;
}

template<typename BuildVector>
inline bool Load(
    const std::string &title_id,
    BuildVector &output
) {
    const std::string path = DatabasePath(title_id);
    if(path.empty())
        return false;

    std::string data;
    if(!ReadFile(path, data))
        return false;

    return Decode(data, title_id, output);
}

template<typename BuildVector>
inline bool Encode(
    const std::string &title_id,
    const BuildVector &input,
    std::string &output
) {
    output.clear();

    if(!ValidTitleId(title_id) || input.size() > 128)
        return false;

    json_object *root = json_object_new_object();
    json_object *builds = json_object_new_array();

    if(!root || !builds) {
        if(root) json_object_put(root);
        if(builds) json_object_put(builds);
        return false;
    }

    json_object_object_add(
        root, "schema", json_object_new_int(1)
    );
    json_object_object_add(
        root, "title_id",
        json_object_new_string(
            cheatscan::NormalizeBuildId(title_id).c_str()
        )
    );
    json_object_object_add(root, "builds", builds);

    bool valid = true;
    std::vector<std::string> seen_ids;

    for(const auto &build : input) {
        const std::string bid =
            cheatscan::NormalizeBuildId(build.build_id);

        if(!cheatscan::ValidBuildId(bid) ||
           build.codes.size() > 512) {
            valid = false;
            break;
        }

        for(const auto &seen : seen_ids) {
            if(seen == bid)
                valid = false;
        }
        if(!valid) break;
        seen_ids.push_back(bid);

        json_object *item = json_object_new_object();
        json_object *codes = json_object_new_array();

        if(!item || !codes) {
            if(item) json_object_put(item);
            if(codes) json_object_put(codes);
            valid = false;
            break;
        }

        json_object_object_add(
            item, "build_id", json_object_new_string(bid.c_str())
        );
        json_object_object_add(item, "cheats", codes);
        json_object_array_add(builds, item);

        for(const auto &cheat : build.codes) {
            if(cheat.name.empty() ||
               cheat.name.size() > 160 ||
               cheat.code.empty() ||
               cheat.code.size() > 65536) {
                valid = false;
                break;
            }

            json_object *entry = json_object_new_object();
            if(!entry) {
                valid = false;
                break;
            }

            json_object_object_add(
                entry, "name",
                json_object_new_string_len(
                    cheat.name.data(),
                    static_cast<int>(cheat.name.size())
                )
            );
            json_object_object_add(
                entry, "code",
                json_object_new_string_len(
                    cheat.code.data(),
                    static_cast<int>(cheat.code.size())
                )
            );
            json_object_array_add(codes, entry);
        }

        if(!valid) break;
    }

    // NEBULOX_20W2A_VALIDATION
    // Validate the complete serialized structure before accepting it.
    // This also detects duplicate name+code pairs.
    if(valid) {
        const char *text = json_object_to_json_string_ext(
            root, JSON_C_TO_STRING_PLAIN
        );
        if(text) output = text;
        valid = !output.empty() &&
            output.size() <= MaxDatabaseBytes;
    }

    json_object_put(root);

    // NEBULOX_20W2E2_INTEGRITY_GUARD
    // Verify that encoding and decoding preserve every cheat.
    if(valid) {
        BuildVector verified;

        valid = Decode(output, title_id, verified);

        if(valid && verified.size() != input.size())
            valid = false;

        if(valid) {
            for(const auto &source_build : input) {
                const std::string source_id =
                    cheatscan::NormalizeBuildId(
                        source_build.build_id
                    );

                unsigned matching_builds = 0;

                for(const auto &saved_build : verified) {
                    if(saved_build.build_id != source_id)
                        continue;

                    ++matching_builds;

                    if(saved_build.codes.size() !=
                       source_build.codes.size()) {
                        valid = false;
                        break;
                    }

                    for(const auto &source_cheat :
                        source_build.codes) {

                        unsigned matches = 0;

                        for(const auto &saved_cheat :
                            saved_build.codes) {

                            if(saved_cheat.name ==
                                   source_cheat.name &&
                               saved_cheat.code ==
                                   source_cheat.code) {
                                ++matches;
                            }
                        }

                        if(matches != 1) {
                            valid = false;
                            break;
                        }
                    }

                    if(!valid)
                        break;
                }

                if(matching_builds != 1) {
                    valid = false;
                    break;
                }

                if(!valid)
                    break;
            }
        }
    }

    if(!valid)
        output.clear();

    return valid;
}

// Initial creation only. Existing databases are NEVER overwritten
// in 20W1. Transactional update/merge follows in 20W2.
template<typename BuildVector>
inline bool CreateNew(
    const std::string &title_id,
    const BuildVector &input
) {
    const std::string path = DatabasePath(title_id);
    if(path.empty())
        return false;

    // NEBULOX_20W2E8C8B_CREATE_NEW_SAFE
    // Only ENOENT means the database is genuinely missing.
    struct stat st {};
    if(lstat(path.c_str(), &st) == 0)
        return false;
    if(errno != ENOENT)
        return false;

    std::string data;
    if(!Encode(title_id, input, data))
        return false;

    // Verify that our serialized data can be read back.
    BuildVector checked;
    if(!Decode(data, title_id, checked))
        return false;

    // Never create directories implicitly in this stage.
    const std::string dir = nebulox::sd::CheatDatabase;
    if(stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
        return false;

    // NEBULOX_20W2E8B_EXCLUSIVE_CREATE
    // Never overwrite an existing temporary or recovery file.
    const std::string temporary = path + ".tmp";
    const std::string backup_path = path + ".bak";

    struct stat temp_st {};

    if(lstat(temporary.c_str(), &temp_st) == 0)
        return false;
    if(errno != ENOENT)
        return false;

    if(lstat(backup_path.c_str(), &temp_st) == 0)
        return false;
    if(errno != ENOENT)
        return false;

    const int fd = open(
        temporary.c_str(),
        O_WRONLY | O_CREAT | O_EXCL,
        0600
    );

    if(fd < 0)
        return false;

    FILE *f = fdopen(fd, "wb");

    if(!f) {
        close(fd);
        return false;
    }

    const bool written =
        fwrite(data.data(), 1, data.size(), f) == data.size();

    const bool flushed = written && fflush(f) == 0;
    const bool synced = flushed && fsync(fileno(f)) == 0;
    const bool closed = fclose(f) == 0;

    if(!written || !flushed || !synced || !closed) {
        // Preserve failed temporary data for recovery.
        return false;
    }

    // Exclusive create is not guaranteed by rename; this stage
    // is intended for single-threaded controlled initialization.
    // Recheck immediately before final publication.
    // Preserve .tmp on errors for explicit recovery.
    if(lstat(path.c_str(), &st) == 0)
        return false;
    if(errno != ENOENT)
        return false;

    if(rename(temporary.c_str(), path.c_str()) != 0)
        return false;

    return true;
}


// NEBULOX_20W2B_SAFE_UPDATE
// Only NEBULOX database files are written.
// No Atmosphere writes, cheat activation or Build-ID verification.

enum class SaveResult {
    Saved,
    Unchanged,
    InvalidInput,
    CorruptDatabase,
    RecoveryRequired,
    IoError
};

inline bool RegularFileExists(const std::string &path) {
    struct stat st {};
    return lstat(path.c_str(), &st) == 0 &&
           S_ISREG(st.st_mode);
}

// NEBULOX_20W2E8C5_SAFE_FILE_STATUS
// Distinguish genuinely missing files from filesystem errors.
enum class FileStatus {
    Exists,
    Missing,
    Error
};

inline FileStatus InspectFileStatus(
    const std::string &path
) {
    struct stat st {};

    if(lstat(path.c_str(), &st) == 0)
        return FileStatus::Exists;

    return errno == ENOENT
        ? FileStatus::Missing
        : FileStatus::Error;
}

inline bool PathExists(const std::string &path) {
    struct stat st {};
    return lstat(path.c_str(), &st) == 0;
}

// NEBULOX_20W2E8C1_RECOVERY_STATE
// Read-only classification. No files are modified.
enum class DatabaseRecoveryState {
    Missing,
    Healthy,
    HealthyWithBackup,
    RecoveryRequired
};

inline DatabaseRecoveryState InspectDatabaseState(
    const std::string &title_id
) {
    const std::string path = DatabasePath(title_id);

    if(path.empty())
        return DatabaseRecoveryState::RecoveryRequired;

    // NEBULOX_20W2E8C6_SAFE_RECOVERY
    const FileStatus main_status = InspectFileStatus(path);
    const FileStatus temp_status = InspectFileStatus(path + ".tmp");
    const FileStatus backup_status = InspectFileStatus(path + ".bak");
    const FileStatus previous_status = InspectFileStatus(path + ".bak.prev");

    // Any filesystem error must stop database operations.
    if(main_status == FileStatus::Error ||
       temp_status == FileStatus::Error ||
       backup_status == FileStatus::Error ||
       previous_status == FileStatus::Error)
        return DatabaseRecoveryState::RecoveryRequired;

    const bool main_exists = main_status == FileStatus::Exists;
    const bool temp_exists = temp_status == FileStatus::Exists;
    const bool backup_exists = backup_status == FileStatus::Exists;

    if(temp_exists ||
       previous_status == FileStatus::Exists)
        return DatabaseRecoveryState::RecoveryRequired;

    if(!main_exists && backup_exists)
        return DatabaseRecoveryState::RecoveryRequired;

    if(!main_exists)
        return DatabaseRecoveryState::Missing;

    if(!RegularFileExists(path))
        return DatabaseRecoveryState::RecoveryRequired;

    if(backup_exists &&
       !RegularFileExists(path + ".bak"))
        return DatabaseRecoveryState::RecoveryRequired;

    return backup_exists
        ? DatabaseRecoveryState::HealthyWithBackup
        : DatabaseRecoveryState::Healthy;
}

// NEBULOX_20W2E8C2_VALIDATED_RECOVERY
// Validate actual database content without modifying any files.
template<typename BuildVector>
inline DatabaseRecoveryState InspectValidatedDatabaseState(
    const std::string &title_id
) {
    const auto state = InspectDatabaseState(title_id);

    if(state == DatabaseRecoveryState::Missing ||
       state == DatabaseRecoveryState::RecoveryRequired)
        return state;

    const std::string path = DatabasePath(title_id);

    BuildVector main_data;

    if(!Load(title_id, main_data))
        return DatabaseRecoveryState::RecoveryRequired;

    if(state == DatabaseRecoveryState::HealthyWithBackup) {
        const std::string backup_path = path + ".bak";

        std::string backup_bytes;

        if(!ReadFile(backup_path, backup_bytes))
            return DatabaseRecoveryState::RecoveryRequired;

        BuildVector backup_data;

        if(!Decode(backup_bytes, title_id, backup_data))
            return DatabaseRecoveryState::RecoveryRequired;
    }

    return state;
}


// NEBULOX_20W2E8E0P_ROTATION_PRECHECK
// Read-only precheck. Does not rename, delete or write files.
template<typename BuildVector>
inline bool CanPrepareBackupRotation(
    const std::string &title_id
) {
    const std::string path = DatabasePath(title_id);

    if(path.empty())
        return false;

    const auto state =
        InspectValidatedDatabaseState<BuildVector>(title_id);

    if(state != DatabaseRecoveryState::HealthyWithBackup)
        return false;

    // Existing recovery artifacts must never be overwritten.
    if(InspectFileStatus(path + ".tmp") != FileStatus::Missing)
        return false;

    if(InspectFileStatus(path + ".bak.prev") != FileStatus::Missing)
        return false;

    return true;
}


// NEBULOX_8E0U_VERSIONED_BACKUP_DISCOVERY
// Read-only. Never deletes or overwrites an existing backup.
// The history limit is intentionally conservative.
inline bool FindNextVersionedBackup(
    const std::string &database_path,
    std::string &output_path
) {
    output_path.clear();

    if(database_path.empty())
        return false;

    // Maximum 1000 versioned backup files per game.
    for(unsigned index = 1; index <= 1000; ++index) {
        char suffix[32] = {};

        const int written = snprintf(
            suffix,
            sizeof(suffix),
            ".bak.%04u",
            index
        );

        if(written <= 0 ||
           static_cast<size_t>(written) >= sizeof(suffix))
            return false;

        const std::string candidate =
            database_path + suffix;

        const FileStatus status =
            InspectFileStatus(candidate);

        if(status == FileStatus::Error)
            return false;

        if(status == FileStatus::Missing) {
            output_path = candidate;
            return true;
        }
    }

    return false;
}

// NEBULOX_FIX7_55Z_FIRST_RUN_DATABASE_BOOTSTRAP
// The parent folder may be absent on a freshly prepared SD card.
// Create directories only; never overwrite, unlink or rename user data.
inline bool EnsureDatabaseDirectory() {
    const char *root = nebulox::sd::Root;
    const char *base = nebulox::sd::Cheats;
    const char *dir = nebulox::sd::CheatDatabase;

    struct stat st {};

    // An existing NEBULOX root is mandatory. Refuse symlinks/files.
    if(lstat(root, &st) != 0 || !S_ISDIR(st.st_mode))
        return false;

    if(lstat(base, &st) != 0) {
        if(errno != ENOENT)
            return false;
        if(mkdir(base, 0700) != 0 && errno != EEXIST)
            return false;
    }
    if(lstat(base, &st) != 0 || !S_ISDIR(st.st_mode))
        return false;

    if(lstat(dir, &st) != 0) {
        if(errno != ENOENT)
            return false;
        if(mkdir(dir, 0700) != 0 && errno != EEXIST)
            return false;
    }
    return lstat(dir, &st) == 0 && S_ISDIR(st.st_mode);
}

inline bool WriteTemporary(
    const std::string &path,
    const std::string &data
) {
    if(data.empty() || data.size() > MaxDatabaseBytes)
        return false;

    // Never overwrite a leftover temporary file.
    if(PathExists(path))
        return false;

    // NEBULOX_20W2E1_EXCLUSIVE_TEMP
    // Atomic exclusive creation: never truncate an existing file.
    const int fd = open(
        path.c_str(),
        O_WRONLY | O_CREAT | O_EXCL,
        0600
    );

    if(fd < 0)
        return false;

    FILE *f = fdopen(fd, "wb");

    if(!f) {
        close(fd);
        return false;
    }

    const bool written =
        fwrite(data.data(), 1, data.size(), f) == data.size();

    const bool flushed = written && fflush(f) == 0;
    const bool synced = flushed && fsync(fileno(f)) == 0;
    const bool closed = fclose(f) == 0;

    if(!written || !flushed || !synced || !closed) {
        // Preserve a failed temporary file for diagnostics.
        return false;
    }

    return true;
}

// NEBULØX_8E0Z_EXCLUSIVE_BACKUP_COPY
// Exclusive destination creation via WriteTemporary.
// Existing source backup is not modified.
// Failed copies remain available for inspection.
inline bool CopyBackupExclusive(
    const std::string &source_path,
    const std::string &destination_path
) {
    if(source_path.empty() ||
       destination_path.empty() ||
       source_path == destination_path)
        return false;

    if(!RegularFileExists(source_path))
        return false;

    if(InspectFileStatus(destination_path) != FileStatus::Missing)
        return false;

    std::string data;
    if(!ReadFile(source_path, data))
        return false;

    if(!WriteTemporary(destination_path, data))
        return false;

    std::string verified;
    if(!ReadFile(destination_path, verified))
        return false;

    return verified == data;
}


// NEBULOX_FIX7_38_SEMANTIC_DUPLICATE_GUARD
// Comparison-only canonicalization. Never changes stored names or opcodes.
namespace smartidentity738 {
inline bool Space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}
inline std::string Trim(const std::string &s) {
    size_t first = 0, last = s.size();
    while(first < last && Space(static_cast<unsigned char>(s[first]))) ++first;
    while(last > first && Space(static_cast<unsigned char>(s[last - 1]))) --last;
    return s.substr(first, last - first);
}
inline std::string Name(const std::string &raw) {
    std::string s = Trim(raw);
    if(s.size() >= 2 && s.front() == '[' && s.back() == ']')
        s = Trim(s.substr(1, s.size() - 2));
    std::string output;
    bool pending_space = false;
    for(unsigned char c : s) {
        if(Space(c)) { pending_space = !output.empty(); continue; }
        if(pending_space) output += ' ';
        pending_space = false;
        // ASCII-only case-folding; non-ASCII bytes are preserved.
        output += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    return output;
}
inline bool IsHex(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
           (c >= 'a' && c <= 'f');
}
inline bool Code(const std::string &raw, const std::string &name,
                 std::string &output) {
    output.clear();
    bool first_line = true;
    size_t pos = 0;
    while(pos < raw.size()) {
        const size_t end = raw.find('\n', pos);
        const std::string line = Trim(raw.substr(pos, end == std::string::npos
                                                ? std::string::npos : end - pos));
        pos = (end == std::string::npos) ? raw.size() : end + 1;
        if(line.empty()) continue;
        if(first_line) {
            first_line = false;
            if(line.size() >= 2 && line.front() == '[' && line.back() == ']' &&
               Name(line) == Name(name)) continue; // embedded header only
        }
        std::string normalized_line;
        size_t i = 0;
        while(i < line.size()) {
            while(i < line.size() && Space(static_cast<unsigned char>(line[i]))) ++i;
            if(i == line.size()) break;
            const size_t start = i;
            while(i < line.size() && !Space(static_cast<unsigned char>(line[i]))) ++i;
            if(i - start != 8) return false; // Atmosphere opcode = 8 hex digits per word
            if(!normalized_line.empty()) normalized_line += ' ';
            for(size_t k = start; k < i; ++k) {
                const unsigned char c = static_cast<unsigned char>(line[k]);
                if(!IsHex(c)) return false;
                normalized_line += static_cast<char>(c >= 'a' && c <= 'f' ? c - 32 : c);
            }
        }
        if(normalized_line.empty()) return false;
        if(!output.empty()) output += '\n';
        output += normalized_line;
    }
    return !output.empty();
}
} // namespace smartidentity738

template<typename BuildVector>
inline bool MergeBuildsInPlace(
    BuildVector &destination,
    const BuildVector &incoming,
    unsigned &added
) {
    added = 0;

    for(const auto &build : incoming) {
        if(!cheatscan::ValidBuildId(build.build_id))
            return false;

        if(build.codes.size() > 512)
            return false;

        for(const auto &cheat : build.codes) {
            if(cheat.name.empty() ||
               cheat.name.size() > 160 ||
               cheat.code.empty() ||
               cheat.code.size() > 65536)
                return false;

            // FIX7.38: compare canonical identity, not raw formatting.
            // On same-name different-code collision, FAIL before SaveMerged.
            const std::string requested_name_738 =
                smartidentity738::Name(cheat.name);
            std::string requested_code_738;
            if(requested_name_738.empty() ||
               !smartidentity738::Code(cheat.code, cheat.name,
                                       requested_code_738))
                return false;
            bool duplicate = false;
            for(const auto &existing_build : destination) {
                if(cheatscan::NormalizeBuildId(
                    existing_build.build_id
                ) != cheatscan::NormalizeBuildId(build.build_id))
                    continue;
                for(const auto &existing : existing_build.codes) {
                    if(smartidentity738::Name(existing.name) !=
                       requested_name_738) continue;
                    std::string existing_code_738;
                    if(!smartidentity738::Code(existing.code, existing.name,
                                               existing_code_738))
                        return false; // ambiguous legacy entry: no write
                    if(existing_code_738 != requested_code_738)
                        return false; // same name, different opcodes: conflict
                    duplicate = true; // keep checking for conflicting variants
                }
            }
            if(duplicate)
                continue;

            if(!cheatscan::MergeCheat(
                destination,
                build.build_id,
                cheat.name,
                cheat.code
            ))
                return false;

            ++added;
        }
    }

    return true;
}

template<typename BuildVector>
inline bool MergeBuilds(
    BuildVector &destination,
    const BuildVector &incoming,
    unsigned &added
) {
    added = 0;

    // Transactional merge: never modify the original on failure.
    BuildVector candidate = destination;
    unsigned staged_added = 0;

    if(!MergeBuildsInPlace(candidate, incoming, staged_added))
        return false;

    destination.swap(candidate);
    added = staged_added;
    return true;
}

template<typename BuildVector>
inline SaveResult SaveMerged(
    const std::string &title_id,
    const BuildVector &incoming,
    unsigned &added
) {
    added = 0;

    const std::string path = DatabasePath(title_id);
    if(path.empty())
        return SaveResult::InvalidInput;

    if(!EnsureDatabaseDirectory())
        return SaveResult::IoError;

    const std::string temporary = path + ".tmp";
    const std::string backup = path + ".bak";

    // NEBULOX_20W2E8C7_SAVE_GUARD
    // Never treat filesystem errors as missing database files.
    const FileStatus main_status = InspectFileStatus(path);
    const FileStatus temp_status = InspectFileStatus(temporary);
    const FileStatus backup_status = InspectFileStatus(backup);
    const FileStatus previous_status = InspectFileStatus(path + ".bak.prev");

    if(main_status == FileStatus::Error ||
       temp_status == FileStatus::Error ||
       backup_status == FileStatus::Error ||
       previous_status == FileStatus::Error)
        return SaveResult::IoError;

    // Leftover temporary data requires explicit recovery.
    if(temp_status == FileStatus::Exists ||
       previous_status == FileStatus::Exists)
        return SaveResult::RecoveryRequired;

    BuildVector merged;

    const bool exists = main_status == FileStatus::Exists;

    if(exists) {
        if(!RegularFileExists(path))
            return SaveResult::CorruptDatabase;

        if(!Load(title_id, merged))
            return SaveResult::CorruptDatabase;
    }

    // NEBULOX_8E0V_VERSIONED_ROTATION_GUARD
    const bool rotate_backup =
        backup_status == FileStatus::Exists;

    std::string numbered_backup;

    if(rotate_backup) {
        if(!exists)
            return SaveResult::RecoveryRequired;

        // The active database and existing backup must validate.
        BuildVector verified_backup;
        std::string backup_data;

        if(!Load(title_id, verified_backup) ||
           !ReadFile(backup, backup_data) ||
           !Decode(backup_data, title_id, verified_backup))
            return SaveResult::RecoveryRequired;

        if(!FindNextVersionedBackup(path, numbered_backup))
            return SaveResult::RecoveryRequired;
    }

    unsigned new_entries = 0;

    if(!MergeBuilds(merged, incoming, new_entries))
        return SaveResult::InvalidInput;

    if(exists && new_entries == 0)
        return SaveResult::Unchanged;

    std::string serialized;
    if(!Encode(title_id, merged, serialized))
        return SaveResult::InvalidInput;

    if(!WriteTemporary(temporary, serialized))
        return SaveResult::IoError;

    // Verify the actual temporary bytes on disk.

    std::string written_data;
    BuildVector written_builds;

    if(!ReadFile(temporary, written_data) ||
       !Decode(written_data, title_id, written_builds) ||
       written_data != serialized) {
        return SaveResult::IoError;
    }

    // NEBULOX_8E1A_VERIFIED_BACKUP_ROTATION
    // Preserve the previous backup in exclusive numbered history.
    if(rotate_backup) {
        if(InspectFileStatus(numbered_backup) != FileStatus::Missing)
            return SaveResult::RecoveryRequired;

        if(!CopyBackupExclusive(backup, numbered_backup))
            return SaveResult::RecoveryRequired;

        // The original .bak is still present at this point.
        // Do not proceed unless the copy matches its source.
        std::string old_backup_data;
        std::string numbered_backup_data;

        if(!ReadFile(backup, old_backup_data) ||
           !ReadFile(numbered_backup, numbered_backup_data) ||
           old_backup_data != numbered_backup_data)
            return SaveResult::RecoveryRequired;
    }

    // NEBULOX_8E1D_NONOVERWRITING_BACKUP_ROTATION
    // Preserve every existing backup without replacing a destination.
    if(exists) {
        if(rotate_backup) {
            // Numbered history was copied and verified above.
            // Move the old backup out of the destination path.
            const std::string recovery_backup = path + ".bak.prev";

            if(InspectFileStatus(recovery_backup) != FileStatus::Missing)
                return SaveResult::RecoveryRequired;

            if(rename(backup.c_str(), recovery_backup.c_str()) != 0)
                return SaveResult::RecoveryRequired;
        }

        // Destination must be absent. Never replace a backup.
        if(InspectFileStatus(backup) != FileStatus::Missing)
            return SaveResult::RecoveryRequired;

        if(rename(path.c_str(), backup.c_str()) != 0)
            return SaveResult::RecoveryRequired;
    }

    if(rename(temporary.c_str(), path.c_str()) != 0) {
        // Preserve recovery files for explicit inspection.
        return SaveResult::RecoveryRequired;
    }

    // Check the final database after the rename.
    BuildVector final_check;
    if(!Load(title_id, final_check)) {
        if(exists) {
            // Do not delete the damaged primary automatically.
            // Keep .bak for recovery.
        }
        return SaveResult::RecoveryRequired;
    }

    // Keep .bak after success as an additional recovery point.
    // The next successful update can rotate it safely.
    // NEBULOX_8E1E_VERIFIED_ROTATION_CLEANUP
    // The previous backup is already preserved in numbered history.
    // Remove only the redundant recovery copy after successful validation.
    if(rotate_backup) {
        const std::string recovery_backup = path + ".bak.prev";

        std::string recovery_bytes;
        std::string numbered_bytes;

        if(!ReadFile(recovery_backup, recovery_bytes) ||
           !ReadFile(numbered_backup, numbered_bytes) ||
           recovery_bytes != numbered_bytes)
            return SaveResult::RecoveryRequired;

        if(std::remove(recovery_backup.c_str()) != 0)
            return SaveResult::RecoveryRequired;
    }

    added = new_entries;
    return SaveResult::Saved;
}

} // namespace cheatdb
} // namespace nebulox
