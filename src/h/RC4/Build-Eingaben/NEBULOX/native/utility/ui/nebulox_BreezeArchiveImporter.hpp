#pragma once

// NEBULØX FUNCTION-14G.20N
// Read-only Breeze TXT archive importer.
// No extraction to SD, no cheat activation.

#include "nebulox_UniversalCheatScanner.hpp"
#include "nebulox_AtmosphereTxtParser.hpp"
#include "nebulox_CheatMerge.hpp"
#include "nebulox_UniversalJsonImporter.hpp"
#include "nebulox_CheatJsonValidator.hpp"

#include <atomic>
#include <archive.h>
#include <archive_entry.h>

#include <cstdio>
#include <sys/stat.h>
#include <string>

namespace nebulox {
namespace cheatscan {

struct ImportStats {
    unsigned files_matched = 0;
    unsigned files_imported = 0;
    unsigned cheats_added = 0;
    // NEBULOX_8E1N_DUPLICATE_COUNTER: exact name+code matches.
    unsigned cheats_duplicates = 0;
    unsigned files_rejected = 0;
    bool limit_reached = false;
    // NEBULOX_8E1J_REASON: first failure only, no file writes.
    std::string first_rejection_reason;
    std::string first_rejection_path;
};

inline bool ReadBoundedArchiveEntry(
    struct archive *arc,
    std::string &output,
    size_t max_size = 1024 * 1024
) {
    output.clear();

    char buffer[8192];

    while(true) {
        const la_ssize_t n =
            archive_read_data(arc, buffer, sizeof(buffer));

        if(n == 0)
            return true;

        if(n < 0)
            return false;

        if(static_cast<size_t>(n) >
           max_size - output.size()) {
            return false;
        }

        output.append(buffer, static_cast<size_t>(n));
    }
}

template<typename BuildVector>
inline ImportStats ImportBreezeArchive(
    const std::string &archive_path,
    const std::string &wanted_title,
    BuildVector &builds,
    const std::atomic_bool* cancelled = nullptr,
    std::size_t input_limit = 256 * 1024 * 1024
) {
    ImportStats stats;
    // Capture first rejection without changing existing counters.
    const auto reject = [&](const char *reason, const std::string &path) {
        ++stats.files_rejected;
        if(stats.first_rejection_reason.empty()) {
            stats.first_rejection_reason = reason;
            stats.first_rejection_path = path;
        }
    };

    // Reject oversized archive files before opening.
    struct stat archive_info {};

    if(stat(archive_path.c_str(), &archive_info) != 0 ||
       archive_info.st_size < 0 ||
       archive_info.st_size > 256LL * 1024 * 1024) {
        reject("ARCHIVE STAT/SIZE", archive_path);
        return stats;
    }

    struct archive *arc = archive_read_new();
    if(!arc) {
        reject("ARCHIVE ALLOC", archive_path);
        return stats;
    }

    archive_read_support_filter_all(arc);
    archive_read_support_format_7zip(arc);
    archive_read_support_format_zip(arc);
    archive_read_support_format_rar(arc);
    archive_read_support_format_rar5(arc);

    if(archive_read_open_filename(
        arc, archive_path.c_str(), 16384
    ) != ARCHIVE_OK) {
        reject("ARCHIVE OPEN", archive_path);
        archive_read_free(arc);
        return stats;
    }

    struct archive_entry *entry = nullptr;
    unsigned visited = 0;
    std::size_t input_bytes = 0;

    int header_status = ARCHIVE_OK;

    while((header_status =
        archive_read_next_header(arc, &entry)) == ARCHIVE_OK) {

        if(++visited > 20000 || (cancelled && cancelled->load())) {
            stats.limit_reached = true;
            break;
        }

        // Ignore directories, links and other non-regular entries.
        if(archive_entry_filetype(entry) != AE_IFREG) {
            archive_read_data_skip(arc);
            continue;
        }

        const char *raw_path = archive_entry_pathname(entry);

        Entry parsed;
        if(!raw_path ||
           !ParsePath(raw_path, parsed) ||
           parsed.title_id != NormalizeBuildId(wanted_title)) {
            archive_read_data_skip(arc);
            continue;
        }

        const auto entry_size = archive_entry_size(entry);
        if (entry_size < 0 || static_cast<std::uint64_t>(entry_size) > input_limit - input_bytes) {
            stats.limit_reached = true;
            break;
        }
        input_bytes += static_cast<std::size_t>(entry_size);

        // NEBULØX FUNCTION-14G.20T2
        // Read JSON from any supported archive.
        if(parsed.json) {
            if(stats.files_matched >= 256) {
                stats.limit_reached = true;
                break;
            }

            ++stats.files_matched;

            const la_int64_t size = archive_entry_size(entry);

            if(size <= 0 || size > 1024 * 1024) {
                reject("JSON SIZE", (raw_path ? std::string(raw_path) : archive_path));
                archive_read_data_skip(arc);
                continue;
            }

            std::string content;

            if(!ReadBoundedArchiveEntry(arc, content)) {
                reject("JSON READ", (raw_path ? std::string(raw_path) : archive_path));
                continue;
            }

            // NEBULOX_20W2E7C2_ARCHIVE_JSON_ACCOUNTING
            if(!ValidateCheatJson(content)) {
                reject("JSON VALIDATION", (raw_path ? std::string(raw_path) : archive_path));
                continue;
            }

            const auto json_stats =
                ImportCheatJsonDetailed(content, builds);

            if(!json_stats.valid || json_stats.rejected > 0) {
                reject("JSON IMPORT", (raw_path ? std::string(raw_path) : archive_path));
            }

            if(json_stats.valid) {
                ++stats.files_imported;
                stats.cheats_added += json_stats.added;
                stats.cheats_duplicates += json_stats.duplicates;
            }

            continue;
        }

        if(stats.files_matched >= 256) {
            stats.limit_reached = true;
            break;
        }

        ++stats.files_matched;

        const la_int64_t declared_size =
            archive_entry_size(entry);

        if(declared_size < 0 ||
           declared_size > 1024 * 1024) {
            reject("TXT SIZE", (raw_path ? std::string(raw_path) : archive_path));
            archive_read_data_skip(arc);
            continue;
        }

        std::string content;
        if(!ReadBoundedArchiveEntry(arc, content)) {
            reject("TXT READ", (raw_path ? std::string(raw_path) : archive_path));
            continue;
        }

        const auto result = ParseAtmosphereTxt(content);

        if(result.cheats.empty() ||
           result.truncated ||
           result.invalid_lines > 0) {
            reject("TXT PARSE", (raw_path ? std::string(raw_path) : archive_path));
            continue;
        }

        ++stats.files_imported;

        // NEBULOX_20W2E7B_ARCHIVE_TXT_ACCOUNTING
        bool merge_failed = false;

        for(const auto &cheat : result.cheats) {
            const auto status = MergeCheatDetailed(
                builds,
                parsed.build_id,
                cheat.name,
                cheat.code
            );

            if(status == MergeStatus::Added) {
                ++stats.cheats_added;
            }
            else if(status == MergeStatus::Duplicate) {
                ++stats.cheats_duplicates;
            }
            else {
                merge_failed = true;
            }
        }

        if(merge_failed)
            reject("TXT MERGE", (raw_path ? std::string(raw_path) : archive_path));
    }

    if(header_status != ARCHIVE_EOF &&
       !stats.limit_reached) {
        reject("ARCHIVE HEADER", archive_path);
    }

    archive_read_free(arc);
    return stats;
}

} // namespace cheatscan
} // namespace nebulox
