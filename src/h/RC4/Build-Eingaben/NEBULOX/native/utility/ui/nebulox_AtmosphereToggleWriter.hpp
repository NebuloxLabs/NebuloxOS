#pragma once

// NEBULOX_8E4B_ATMOSPHERE_TOGGLE_WRITER
// Safe preparation of Atmosphere toggles.txt.
// This component does not modify a running cheat process.

#include <switch.h>
#include <string>
#include <vector>
#include <set>
#include <cctype>
#include <cstdio>

namespace nebulox::togglewriter {

struct Entry {
    std::string name;
    bool enabled = false;
};

struct Result {
    bool valid = false;
    std::string content;
    std::string error;
};

inline bool ValidName(const std::string &name) {
    if(name.empty() || name.size() >= 64)
        return false;

    for(unsigned char c : name) {
        if(c < 0x20 || c == 0x7F ||
           c == '[' || c == ']')
            return false;
    }

    return true;
}

inline Result Prepare(const std::vector<Entry> &entries) {
    Result result;

    if(entries.empty()) {
        result.error = "Keine Cheats vorhanden.";
        return result;
    }

    std::set<std::string> names;

    for(const auto &entry : entries) {
        if(!ValidName(entry.name)) {
            result.error = "Ungueltiger Cheat-Name.";
            return result;
        }

        if(!names.insert(entry.name).second) {
            result.error = "Doppelter Cheat-Name.";
            return result;
        }

        result.content += "[" + entry.name + "]\n";
        result.content += entry.enabled ? "true\n" : "false\n";

        if(result.content.size() > 512 * 1024) {
            result.error = "Toggle-Datei zu gross.";
            result.content.clear();
            return result;
        }
    }

    result.valid = true;
    return result;
}

} // namespace nebulox::togglewriter


// NEBULOX_8E4C_SAFE_TOGGLE_MERGE
// Pure text transformation. No SD writes in this stage.

namespace nebulox::togglewriter {

inline Result UpdateExisting(
    const std::string &existing,
    const Entry &selected
) {
    Result result;

    if(!ValidName(selected.name)) {
        result.error = "Ungueltiger Cheat-Name.";
        return result;
    }

    if(existing.size() > 512 * 1024) {
        result.error = "Toggle-Datei zu gross.";
        return result;
    }

    std::vector<Entry> entries;
    std::set<std::string> names;

    size_t pos = 0;

    while(pos < existing.size()) {
        const size_t end = existing.find('\n', pos);

        std::string name_line = existing.substr(
            pos,
            end == std::string::npos
                ? std::string::npos
                : end - pos
        );

        if(!name_line.empty() && name_line.back() == '\r')
            name_line.pop_back();

        pos = end == std::string::npos
            ? existing.size()
            : end + 1;

        if(name_line.empty())
            continue;

        if(name_line.size() < 3 ||
           name_line.front() != '[' ||
           name_line.back() != ']') {
            result.error = "Ungueltiger Toggle-Eintrag.";
            return result;
        }

        Entry entry;
        entry.name = name_line.substr(1, name_line.size() - 2);

        if(!ValidName(entry.name) ||
           !names.insert(entry.name).second) {
            result.error = "Ungueltiger oder doppelter Cheat.";
            return result;
        }

        if(pos >= existing.size()) {
            result.error = "Toggle-Wert fehlt.";
            return result;
        }

        const size_t value_end = existing.find('\n', pos);

        std::string value = existing.substr(
            pos,
            value_end == std::string::npos
                ? std::string::npos
                : value_end - pos
        );

        if(!value.empty() && value.back() == '\r')
            value.pop_back();

        pos = value_end == std::string::npos
            ? existing.size()
            : value_end + 1;

        if(value == "true" || value == "1" || value == "on")
            entry.enabled = true;
        else if(value == "false" || value == "0" || value == "off")
            entry.enabled = false;
        else {
            result.error = "Ungueltiger Toggle-Wert.";
            return result;
        }

        entries.push_back(entry);
    }

    bool updated = false;

    for(auto &entry : entries) {
        if(entry.name == selected.name) {
            entry.enabled = selected.enabled;
            updated = true;
            break;
        }
    }

    if(!updated)
        entries.push_back(selected);

    return Prepare(entries);
}

} // namespace nebulox::togglewriter



// NEBULOX_8E4F_SAFE_FILE_WRITER
// Caller MUST verify that no relevant game process is running.
// No writes are permitted if recovery sidecars already exist.

#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>

namespace nebulox::togglewriter {

inline bool ExistsOrError(const std::string &path, bool &exists) {
    struct stat st {};
    if(::lstat(path.c_str(), &st) == 0) {
        exists = true;
        return true;
    }
    if(errno == ENOENT) {
        exists = false;
        return true;
    }
    return false;
}

inline bool ReadText(const std::string &path, std::string &out) {
    struct stat st {};
    if(::lstat(path.c_str(), &st) != 0 ||
       !S_ISREG(st.st_mode) ||
       st.st_size < 0 ||
       st.st_size > 512 * 1024)
        return false;

    FILE *f = std::fopen(path.c_str(), "rb");
    if(!f)
        return false;

    out.resize(static_cast<size_t>(st.st_size));
    const size_t n = std::fread(out.data(), 1, out.size(), f);
    const bool ok = !std::ferror(f);
    const int closed = std::fclose(f);

    return ok && n == out.size() && closed == 0;
}

inline bool WriteExclusive(const std::string &path,
                           const std::string &content) {
    const int fd = ::open(path.c_str(),
                          O_WRONLY | O_CREAT | O_EXCL,
                          0644);
    if(fd < 0)
        return false;

    size_t written = 0;
    while(written < content.size()) {
        const ssize_t n = ::write(fd,
                                  content.data() + written,
                                  content.size() - written);
        if(n <= 0) {
            ::close(fd);
            ::unlink(path.c_str());
            return false;
        }
        written += static_cast<size_t>(n);
    }

    const bool synced = ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0;

    if(!synced || !closed) {
        ::unlink(path.c_str());
        return false;
    }

    return true;
}

inline bool SaveOffline(const std::string &path,
                        const Entry &selected) {
    const std::string temp = path + ".nebulox.tmp";
    const std::string backup = path + ".nebulox.bak";
    const std::string rollback = path + ".nebulox.rollback";

    bool exists = false;
    bool sidecar = false;

    if(!ExistsOrError(path, exists))
        return false;

    for(const auto &candidate : {temp, backup, rollback}) {
        if(!ExistsOrError(candidate, sidecar) || sidecar)
            return false;
    }

    std::string original;
    if(exists && !ReadText(path, original))
        return false;

    const Result merged = UpdateExisting(original, selected);
    if(!merged.valid)
        return false;

    if(!WriteExclusive(temp, merged.content))
        return false;

    if(exists && !WriteExclusive(backup, original))
        return false;

    if(exists && ::rename(path.c_str(), rollback.c_str()) != 0)
        return false;

    if(::rename(temp.c_str(), path.c_str()) != 0) {
        if(exists)
            ::rename(rollback.c_str(), path.c_str());
        return false;
    }

    std::string verified;
    if(!ReadText(path, verified) ||
       verified != merged.content) {
        if(exists) {
            const std::string failed = path + ".nebulox.failed";
            ::rename(path.c_str(), failed.c_str());
            ::rename(rollback.c_str(), path.c_str());
        }
        return false;
    }

    if(exists)
        ::unlink(rollback.c_str());

    return true;
}

} // namespace nebulox::togglewriter
