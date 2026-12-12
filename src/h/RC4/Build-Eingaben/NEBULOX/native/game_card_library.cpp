#include "game_card_library.hpp"
#include "application_label.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <dirent.h>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#include <utility>

namespace game_card_library {
namespace {

constexpr std::array<char, 8> Magic{'N', 'B', 'X', 'C', 'A', 'R', 'D', '1'};
constexpr std::array<size_t, 4> Limits{0x200, 0x100, 0x10, application_label::MaxIconBytes};
using File = std::unique_ptr<FILE, decltype(&std::fclose)>;

std::string pathFor(TitleId id, const std::string& root) {
    return application_label::basePath(id, root + "/") + ".card";
}

std::optional<Metadata> readRecord(const std::string& path) {
    File file(std::fopen(path.c_str(), "rb"), std::fclose);
    std::array<char, Magic.size()> magic{};
    std::array<std::uint32_t, Limits.size()> lengths{};
    if (!file || std::fread(magic.data(), 1, magic.size(), file.get()) != magic.size() ||
        magic != Magic || std::fread(lengths.data(), sizeof(lengths[0]), lengths.size(), file.get()) != lengths.size())
        return {};
    for (size_t i = 0; i < lengths.size(); ++i)
        if (lengths[i] > Limits[i]) return {};

    Metadata data;
    std::array<std::string*, 3> fields{&data.name, &data.publisher, &data.version};
    for (size_t i = 0; i < fields.size(); ++i) {
        auto& field = *fields[i];
        field.resize(lengths[i]);
        if (std::fread(field.data(), 1, field.size(), file.get()) != field.size() ||
            field.find('\0') != std::string::npos) return {};
    }
    data.cover.resize(lengths.back());
    if (std::fread(data.cover.data(), 1, data.cover.size(), file.get()) != data.cover.size() ||
        std::fgetc(file.get()) != EOF || std::ferror(file.get()) ||
        (!data.cover.empty() && !application_label::coverDimensions(data.cover.data(), data.cover.size()))) return {};
    return data;
}

bool writeRecord(const std::string& path, const Metadata& data) {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    const std::array lengths{static_cast<std::uint32_t>(data.name.size()),
                             static_cast<std::uint32_t>(data.publisher.size()),
                             static_cast<std::uint32_t>(data.version.size()),
                             static_cast<std::uint32_t>(data.cover.size())};
    const auto write = [file](const void* bytes, size_t size) {
        return size == 0 || std::fwrite(bytes, 1, size, file) == size;
    };
    const bool written = write(Magic.data(), Magic.size()) && write(lengths.data(), sizeof(lengths)) &&
        write(data.name.data(), data.name.size()) && write(data.publisher.data(), data.publisher.size()) &&
        write(data.version.data(), data.version.size()) && write(data.cover.data(), data.cover.size());
    return std::fclose(file) == 0 && written;
}

void makeDirectory(const std::string& path) {
#ifdef _WIN32
    ::mkdir(path.c_str());
#else
    ::mkdir(path.c_str(), 0777);
#endif
}

bool removeIfPresent(const std::string& path) {
    return std::remove(path.c_str()) == 0 || errno == ENOENT;
}

void prepareDirectory(const std::string& root) {
    if (root.starts_with("sdmc:/")) {
        nebulox::sd::ensureDirectory(root);
        return;
    }
    const auto separator = root.rfind('/');
    if (separator != std::string::npos) makeDirectory(root.substr(0, separator));
    makeDirectory(root);
}

} // namespace

Catalog catalog(const std::string& root) {
    Catalog result;
    auto* directory = opendir(root.c_str());
    if (!directory) return result;
    while (const auto* entry = readdir(directory)) {
        const std::string_view name(entry->d_name);
        if (name.size() < 16) continue;
        const auto suffix = name.substr(16);
        if (suffix != ".card" && suffix != ".card.bak" && suffix != ".card.forgotten") continue;
        TitleId id = 0;
        const auto parsed = std::from_chars(name.data(), name.data() + 16, id, 16);
        if (!id || parsed.ec != std::errc{} || parsed.ptr != name.data() + 16) continue;
        (suffix == ".card.forgotten" ? result.forgotten : result.remembered).push_back(id);
    }
    closedir(directory);
    for (auto* titles : {&result.remembered, &result.forgotten}) {
        std::ranges::sort(*titles);
        titles->erase(std::unique(titles->begin(), titles->end()), titles->end());
    }
    std::erase_if(result.remembered, [&result](TitleId id) {
        return std::ranges::binary_search(result.forgotten, id);
    });
    return result;
}

bool forget(TitleId id, const std::string& root) {
    if (!id) return false;
    prepareDirectory(root);
    const auto path = pathFor(id, root);
    const auto marker = path + ".forgotten";
    // A marker also hides stale NS entries and any metadata left by an interrupted removal.
    FILE* file = std::fopen(marker.c_str(), "wb");
    if (!file || std::fclose(file) != 0) return false;
    std::remove(path.c_str());
    std::remove((path + ".bak").c_str());
    std::remove((path + ".tmp").c_str());
    return true;
}

std::optional<Metadata> read(TitleId id, const std::string& root) {
    const auto path = pathFor(id, root);
    File forgotten(std::fopen((path + ".forgotten").c_str(), "rb"), std::fclose);
    if (forgotten) return {};
    auto data = readRecord(path);
    return data ? std::move(data) : readRecord(path + ".bak");
}

bool remember(TitleId id, Metadata data, const std::string& root) {
    if (!id || data.name.size() > Limits[0] || data.publisher.size() > Limits[1] ||
        data.version.size() > Limits[2] || data.cover.size() > Limits[3] ||
        (!data.cover.empty() && !application_label::coverDimensions(data.cover.data(), data.cover.size()))) return false;

    const auto path = pathFor(id, root);
    const auto backup = path + ".bak";
    const auto primary = readRecord(path);
    const auto previous = primary ? primary : readRecord(backup);
    if (previous) {
        if (data.name.empty()) data.name = previous->name;
        if (data.publisher.empty()) data.publisher = previous->publisher;
        if (data.version.empty()) data.version = previous->version;
        if (data.cover.empty()) data.cover = previous->cover;
        if (data == *previous) return removeIfPresent(path + ".forgotten");
    }

    prepareDirectory(root);
    const auto pending = path + ".tmp";
    if (!writeRecord(pending, data)) return false;
    if (std::rename(pending.c_str(), path.c_str()) != 0) {
        // FAT may refuse to replace a destination. Retain a valid copy during the swap.
        if (errno != EEXIST) return false;
        if (primary) {
            if (std::remove(backup.c_str()) != 0 && errno != ENOENT) return false;
            if (std::rename(path.c_str(), backup.c_str()) != 0) return false;
        } else if (std::remove(path.c_str()) != 0) return false;
        if (std::rename(pending.c_str(), path.c_str()) != 0) return false;
    }
    std::remove(backup.c_str());
    return removeIfPresent(path + ".forgotten");
}

} // namespace game_card_library
