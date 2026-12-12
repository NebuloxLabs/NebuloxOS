#pragma once

// NEBULØX FUNCTION-14G.20L
// Read-only universal cheat discovery.
// No Atmosphere writes. No automatic Build-ID verification.

#include <atomic>
#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace nebulox {
namespace cheatscan {

struct Entry {
    std::string archive;
    std::string path;
    std::string title_id;
    std::string build_id;
    bool json = false;
};

struct Result {
    std::vector<Entry> entries;
    unsigned archives_checked = 0;
    unsigned archives_failed = 0;
    unsigned skipped = 0;
    bool limit_reached = false;
};

inline std::string Upper(std::string s) {
    for(char &c : s)
        c = static_cast<char>(
            std::toupper(static_cast<unsigned char>(c))
        );
    return s;
}

inline bool HexId(const std::string &s) {
    if(s.size() != 16) return false;

    for(char c : s) {
        if(!std::isxdigit(static_cast<unsigned char>(c)))
            return false;
    }
    return true;
}

inline bool EndsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

inline bool ArchiveName(const std::string &name) {
    const auto s = Upper(name);
    return EndsWith(s, ".7Z") ||
           EndsWith(s, ".ZIP") ||
           EndsWith(s, ".RAR");
}

inline bool SafePath(const std::string &path) {
    if(path.empty() || path.size() > 1024) return false;
    if(path[0] == '/' || path[0] == '\\') return false;

    std::string part;
    for(char c : path) {
        if(c == '/' || c == '\\') {
            if(part == "..") return false;
            part.clear();
        } else {
            part += c;
        }
    }
    return part != "..";
}

inline bool ParsePath(const std::string &path, Entry &out) {
    if(!SafePath(path)) return false;

    std::vector<std::string> parts;
    std::string part;

    for(char c : path) {
        if(c == '/' || c == '\\') {
            if(!part.empty()) parts.push_back(part);
            part.clear();
        } else {
            part += c;
        }
    }
    if(!part.empty()) parts.push_back(part);
    if(parts.empty()) return false;

    const std::string filename = Upper(parts.back());

    if(EndsWith(filename, ".JSON")) {
        const auto id = filename.substr(0, filename.size() - 5);
        if(!HexId(id)) return false;

        out.title_id = id;
        out.json = true;
        return true;
    }

    if(!EndsWith(filename, ".TXT")) return false;

    const auto bid = filename.substr(0, filename.size() - 4);
    if(!HexId(bid)) return false;

    // Find a Title-ID anywhere above the TXT file.
    // "Cheat", "cheats", and additional folders are accepted.
    for(size_t i = parts.size() - 1; i > 0; --i) {
        const std::string folder = Upper(parts[i - 1]);

        if(HexId(folder)) {
            out.title_id = folder;
            out.build_id = bid;
            out.json = false;
            return true;
        }
    }

    return false;
}

inline void InspectArchive(
    const std::string &filename,
    const std::string &wanted_title,
    Result &result, const std::atomic_bool* cancelled
) {
    struct stat info{};
    if (::lstat(filename.c_str(), &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || info.st_size > 256LL * 1024 * 1024) {
        ++result.archives_failed;
        return;
    }
    if(result.entries.size() >= 4096 || result.archives_checked >= 8) {
        result.limit_reached = true;
        return;
    }

    ++result.archives_checked;

    struct archive *a = archive_read_new();
    if(!a) {
        ++result.archives_failed;
        return;
    }

    archive_read_support_filter_all(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_zip(a);
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);

    if(archive_read_open_filename(a, filename.c_str(), 16384)
       != ARCHIVE_OK) {
        ++result.archives_failed;
        archive_read_free(a);
        return;
    }

    struct archive_entry *entry = nullptr;
    unsigned inspected = 0;

    while(inspected < 20000 && !(cancelled && cancelled->load()) &&
          archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        ++inspected;

        const char *raw = archive_entry_pathname(entry);

        if(raw && archive_entry_filetype(entry) == AE_IFREG) {
            Entry found;
            found.archive = filename;
            found.path = raw;

            if(ParsePath(found.path, found) &&
               found.title_id == wanted_title) {
                if(result.entries.size() < 4096)
                    result.entries.push_back(found);
                else
                    result.limit_reached = true;
            }
        }

        archive_read_data_skip(a);

        if(result.limit_reached || (cancelled && cancelled->load())) break;
    }

    if(inspected >= 20000) result.limit_reached = true;

    archive_read_free(a);
}

inline Result Scan(
    const std::string &root,
    const std::string &title_id,
    const std::atomic_bool* cancelled = nullptr
) {
    Result result;

    const std::string wanted = Upper(title_id);
    if(!HexId(wanted)) return result;

    struct Folder {
        std::string path;
        unsigned depth;
    };

    std::vector<Folder> folders;
    folders.push_back({root, 0});

    unsigned visited = 0;

    while(!folders.empty() && visited < 4096 &&
          !result.limit_reached && !(cancelled && cancelled->load())) {
        const Folder current = folders.back();
        folders.pop_back();
        ++visited;

        DIR *dir = opendir(current.path.c_str());
        if(!dir) {
            ++result.skipped;
            continue;
        }

        struct dirent *item = nullptr;

        while((item = readdir(dir)) != nullptr) {
            const std::string name = item->d_name;

            if(name == "." || name == "..") continue;

            const std::string path = current.path + "/" + name;

            struct stat st {};
            if(lstat(path.c_str(), &st) != 0) {
                ++result.skipped;
                continue;
            }

            // Do not follow symbolic links.
            if(S_ISLNK(st.st_mode)) continue;

            if(S_ISDIR(st.st_mode)) {
                if(current.depth < 8 && folders.size() < 4096)
                    folders.push_back({path, current.depth + 1});
                else
                    result.limit_reached = true;
            }
            else if(S_ISREG(st.st_mode)) {
                if(ArchiveName(name)) {
                    InspectArchive(path, wanted, result, cancelled);
                }
                else {
                    Entry found;
                    found.path = path;

                    if(ParsePath(
                        path.substr(root.size() + 1), found
                    ) && found.title_id == wanted) {
                        if(result.entries.size() < 4096)
                            result.entries.push_back(found);
                        else
                            result.limit_reached = true;
                    }
                }
            }

            if(result.limit_reached || (cancelled && cancelled->load())) break;
        }

        closedir(dir);
    }

    if(visited >= 4096) result.limit_reached = true;

    return result;
}

} // namespace cheatscan
} // namespace nebulox
