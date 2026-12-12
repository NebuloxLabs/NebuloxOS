#include "game_favorites.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#include <utility>

namespace game_favorites {
namespace {

constexpr char Magic[] = "NBXFAV1\n";
constexpr size_t MaxFavorites = 4096;
enum class Read { Missing, Valid, Failed };

Read readFavorites(const std::string& path, std::vector<std::uint64_t>& games) {
    const std::unique_ptr<FILE, decltype(&std::fclose)> file(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!file) return errno == ENOENT ? Read::Missing : Read::Failed;
    char line[20]{};
    if (!std::fgets(line, sizeof(line), file.get()) || std::string_view(line) != Magic) return Read::Failed;

    std::vector<std::uint64_t> parsed;
    while (std::fgets(line, sizeof(line), file.get())) {
        const auto text = std::string_view(line);
        if (parsed.size() == MaxFavorites || text.size() != 17 || text.back() != '\n') return Read::Failed;
        std::uint64_t id = 0;
        const auto result = std::from_chars(line, line + 16, id, 16);
        if (result.ec != std::errc{} || result.ptr != line + 16 || !id) return Read::Failed;
        parsed.push_back(id);
    }
    if (std::ferror(file.get())) return Read::Failed;
    std::ranges::sort(parsed);
    parsed.erase(std::unique(parsed.begin(), parsed.end()), parsed.end());
    games = std::move(parsed);
    return Read::Valid;
}

bool writeFavorites(const std::string& path, const std::vector<std::uint64_t>& games) {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    bool wrote = std::fputs(Magic, file) != EOF;
    for (const auto id : games) {
        if (!wrote) break;
        wrote = std::fprintf(file, "%016llX\n", static_cast<unsigned long long>(id)) == 17;
    }
    return std::fclose(file) == 0 && wrote;
}

void prepareDirectory(const std::string& path) {
    const auto separator = path.rfind('/');
    if (separator == std::string::npos) return;
    const auto directory = path.substr(0, separator);
    const auto parent = directory.rfind('/');
    if (parent != std::string::npos) ::mkdir(directory.substr(0, parent).c_str(), 0777);
    ::mkdir(directory.c_str(), 0777);
}

} // namespace

Store::Store(std::string path) : path_(std::move(path)) {
    const auto primary = readFavorites(path_, games_);
    hasPrimary_ = primary == Read::Valid;
    if (hasPrimary_) {
        readable_ = true;
        return;
    }
    const auto recovery = readFavorites(path_ + ".bak", games_);
    readable_ = recovery == Read::Valid || (primary == Read::Missing && recovery == Read::Missing);
}

bool Store::contains(std::uint64_t title) const {
    return std::ranges::binary_search(games_, title);
}

bool Store::toggle(std::uint64_t title) {
    if (!readable_ || !title) return false;
    auto updated = games_;
    const auto pos = std::ranges::lower_bound(updated, title);
    if (pos != updated.end() && *pos == title) updated.erase(pos);
    else {
        if (updated.size() >= MaxFavorites) return false;
        updated.insert(pos, title);
    }

    prepareDirectory(path_);
    const auto pending = path_ + ".tmp";
    const auto backup = path_ + ".bak";
    if (!writeFavorites(pending, updated)) return false;
    if (std::rename(pending.c_str(), path_.c_str()) != 0) {
        // FAT can reject replacing an existing path. Keep a readable version throughout the swap.
        if (errno != EEXIST) return false;
        if (hasPrimary_) {
            if (std::remove(backup.c_str()) != 0 && errno != ENOENT) return false;
            if (std::rename(path_.c_str(), backup.c_str()) != 0) return false;
            hasPrimary_ = false;
        } else if (std::remove(path_.c_str()) != 0) return false;
        if (std::rename(pending.c_str(), path_.c_str()) != 0) return false;
    }
    games_ = std::move(updated);
    hasPrimary_ = true;
    std::remove(backup.c_str());
    return true;
}

} // namespace game_favorites
