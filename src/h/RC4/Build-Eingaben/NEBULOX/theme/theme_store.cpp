#include "theme_store.hpp"

#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/stat.h>

namespace themes {
namespace {
Choice readFile(const char* path, bool& missing) {
    auto* file = std::fopen(path, "rb");
    if (!file) {
        missing = errno == ENOENT;
        return {Id::Blue, !missing};
    }
    char data[64];
    const auto length = std::fread(data, 1, sizeof(data), file);
    const auto id = std::ferror(file) || length == sizeof(data)
        ? std::nullopt : decode(std::string_view(data, length));
    std::fclose(file);
    return {id.value_or(Id::Blue), !id.has_value()};
}
} // namespace

Choice readChoice(const char* path) {
    bool missing = false;
    const auto saved = readFile(path, missing);
    if (!missing) return saved;
    bool backupMissing = false;
    return readFile((std::string(path) + ".previous").c_str(), backupMissing);
}

bool writeChoice(const char* path, Id id) {
    const auto previous = std::string(path) + ".previous";
    const auto pending = std::string(path) + ".next";
    struct stat existing{};
    const auto old = ::stat(path, &existing);
    if (old != 0 && errno != ENOENT) return false;
    const bool hadTarget = old == 0;
    if (hadTarget && !S_ISREG(existing.st_mode)) return false;

    auto* file = std::fopen(pending.c_str(), "wb");
    if (!file) return false;
    const std::string line = "NBLX-THEME/1 " + std::string(get(id).slug) + '\n';
    const bool written = std::fwrite(line.data(), 1, line.size(), file) == line.size();
    const bool closed = std::fclose(file) == 0;
    bool missing = false;
    const auto check = readFile(pending.c_str(), missing);
    if (!written || !closed || missing || check.invalid || check.id != id) return false;

    // Preserve either the current choice or an interrupted transaction's backup.
    if (hadTarget && ((std::remove(previous.c_str()) != 0 && errno != ENOENT) ||
                      std::rename(path, previous.c_str()) != 0)) return false;
    if (std::rename(pending.c_str(), path) != 0) {
        if (hadTarget) std::rename(previous.c_str(), path);
        return false;
    }
    std::remove(previous.c_str());
    return true;
}

} // namespace themes
