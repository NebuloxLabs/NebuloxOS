#include "mission_config.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <optional>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace mission_control {
namespace {
constexpr std::size_t ConfigLimit = 64 * 1024;

std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(" \r\t");
    if (first == value.npos) return {};
    return value.substr(first, value.find_last_not_of(" \r\t") - first + 1);
}

bool sameWord(std::string_view left, std::string_view right) {
    return std::ranges::equal(left, right, [](unsigned char a, unsigned char b) {
        return std::tolower(a) == std::tolower(b);
    });
}

struct Entry { std::size_t begin; std::size_t size; };
using Entries = std::array<std::optional<Entry>, Options.size()>;

Entries locate(std::string_view text) {
    Entries entries{};
    std::string_view section;
    std::size_t offset = text.starts_with("\xef\xbb\xbf") ? 3 : 0;
    while (offset < text.size()) {
        const auto stop = std::min(text.find('\n', offset), text.size());
        const auto line = text.substr(offset, stop - offset);
        const auto stripped = trim(line);
        if (stripped.starts_with('[')) {
            const auto bracket = stripped.find(']');
            section = bracket == stripped.npos ? std::string_view{} : trim(stripped.substr(1, bracket - 1));
        } else if (!stripped.empty() && !stripped.starts_with(';') && !stripped.starts_with('#')) {
            const auto separator = line.find_first_of("=:");
            if (separator != line.npos) {
                const auto key = trim(line.substr(0, separator));
                std::size_t valueEnd = line.size();
                for (std::size_t i = separator + 1; i < line.size(); ++i) {
                    if (line[i] == ';' && std::isspace(static_cast<unsigned char>(line[i - 1]))) {
                        valueEnd = i;
                        break;
                    }
                }
                const auto tail = line.substr(separator + 1, valueEnd - separator - 1);
                const auto value = trim(tail);
                const auto first = tail.find_first_not_of(" \r\t");
                const auto start = first != tail.npos ? first : 0;
                for (std::size_t i = 0; i < Options.size(); ++i) {
                    if (sameWord(section, Options[i].section) && sameWord(key, Options[i].key)) {
                        entries[i] = Entry{offset + separator + 1 + start, value.size()};
                        break;
                    }
                }
            }
        }
        if (stop == text.size()) break;
        offset = stop + 1;
    }
    return entries;
}

bool storeFile(const char* path, std::string_view bytes) {
    auto* file = std::fopen(path, "wbx");
    if (!file) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size() && std::fflush(file) == 0;
#ifdef _WIN32
    if (ok) ok = _commit(_fileno(file)) == 0;
#else
    if (ok) ok = fsync(fileno(file)) == 0;
#endif
    if (std::fclose(file) != 0) ok = false;
    if (!ok) std::remove(path);
    return ok;
}

} // namespace

bool validValue(const Option& option, std::string_view value) {
    switch (option.kind) {
        case ValueKind::Toggle:
            return sameWord(value, "true") || sameWord(value, "false");
        case ValueKind::Number: {
            if (value.empty()) return false;
            int number = 0;
            const auto end = value.data() + value.size();
            const auto [position, ec] = std::from_chars(value.data(), end, number);
            return ec == std::errc{} && position == end && number >= option.min && number <= option.max;
        }
        case ValueKind::HostName:
            return value.size() <= 31 && trim(value) == value &&
                   std::ranges::none_of(value, [](unsigned char c) {
                       return c < 32 || c == 127 || c == ';' || c == '#';
                   });
        case ValueKind::HostAddress:
            if (value.empty()) return true;
            if (value.size() != 17) return false;
            for (std::size_t i = 0; i < value.size(); ++i) {
                const auto c = static_cast<unsigned char>(value[i]);
                if (i % 3 == 2 ? c != ':' : !std::isxdigit(c)) return false;
            }
            return true;
    }
    return false;
}

Config readConfig(const char* path) {
    Config config;
    for (std::size_t i = 0; i < Options.size(); ++i) config.values[i] = Options[i].initial;
    auto* file = std::fopen(path, "rb");
    if (!file) {
        if (errno == ENOENT) config.state = ConfigState::Missing;
        return config;
    }

    config.content.resize(ConfigLimit + 1);
    const auto read = std::fread(config.content.data(), 1, config.content.size(), file);
    const bool readOk = !std::ferror(file) && read <= ConfigLimit;
    const bool closed = std::fclose(file) == 0;
    config.content.resize(read);
    if (!readOk || !closed || config.content.find('\0') != std::string::npos) {
        config.content.clear();
        return config;
    }

    config.state = ConfigState::Readable;
    const auto locations = locate(config.content);
    for (std::size_t i = 0; i < Options.size(); ++i) {
        if (locations[i]) {
            const auto entry = *locations[i];
            config.values[i] = config.content.substr(entry.begin, entry.size);
        }
    }
    return config;
}

SaveResult writeConfig(const char* path, const Config& original, const Values& values) {
    if (original.state == ConfigState::Unreadable) return SaveResult::IoError;
    if (original.values == values) return SaveResult::Unchanged;
    const auto current = readConfig(path);
    if (current.state != original.state || current.content != original.content) return SaveResult::Conflict;

    std::string updated = original.content;
    const char* lineEnd = updated.find("\r\n") == std::string::npos ? "\n" : "\r\n";
    for (std::size_t i = 0; i < Options.size(); ++i) {
        if (original.values[i] == values[i]) continue;
        const auto& option = Options[i];
        if (!validValue(option, values[i])) return SaveResult::Invalid;
        if (const auto entry = locate(updated)[i]) {
            updated.replace(entry->begin, entry->size, values[i]);
        } else {
            if (!updated.empty() && updated.back() != '\n') updated += lineEnd;
            updated += '[';
            updated += option.section;
            updated += ']';
            updated += lineEnd;
            updated += option.key;
            updated += '=';
            updated += values[i];
            updated += lineEnd;
        }
    }
    if (updated.size() > ConfigLimit) return SaveResult::Invalid;
    const std::string pending = std::string(path) + ".nebulox.tmp";
    if (!storeFile(pending.c_str(), updated)) return SaveResult::IoError;

    // Keep every pre-edit version. On FAT and on Windows, a rename can fail if
    // its destination exists, so move the original aside before publishing.
    std::string backup;
    if (original.state == ConfigState::Readable) {
        for (unsigned slot = 0; slot < 100; ++slot) {
            const auto candidate = std::string(path) + ".nebulox.bak." + std::to_string(slot);
            if (auto* existing = std::fopen(candidate.c_str(), "rb")) {
                std::fclose(existing);
                continue;
            }
            if (errno != ENOENT || std::rename(path, candidate.c_str()) != 0) break;
            backup = candidate;
            break;
        }
        if (backup.empty()) {
            std::remove(pending.c_str());
            return SaveResult::IoError;
        }
    }
    if (std::rename(pending.c_str(), path) == 0) return SaveResult::Saved;
    if (!backup.empty() && std::rename(backup.c_str(), path) != 0) return SaveResult::RestoreNeeded;
    std::remove(pending.c_str());
    return SaveResult::IoError;
}

} // namespace mission_control
