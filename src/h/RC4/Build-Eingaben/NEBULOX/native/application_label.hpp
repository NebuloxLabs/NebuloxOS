#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace application_label {

inline constexpr char CacheRoot[] = "sdmc:/ulaunch/cache/app/";
inline constexpr size_t MaxIconBytes = 0x20000;

// uLaunch v1.2.6 stores only a localized name, author and display version.
// Cached names and images are display data only.
struct CachedName {
    std::string name;
    std::string publisher;
    std::string version;
};

inline std::string basePath(std::uint64_t title, const std::string& root) {
    char id[17]{};
    std::snprintf(id, sizeof(id), "%016llX", static_cast<unsigned long long>(title));
    return root + id;
}

inline CachedName name(std::uint64_t title, const std::string& root = CacheRoot) {
    if (!title) return {};
    struct Metadata { char name[0x200], author[0x100], version[0x10]; } data{};
    static_assert(sizeof(Metadata) == 784);
    auto* file = std::fopen((basePath(title, root) + ".nacp.meta").c_str(), "rb");
    if (!file) return {};
    const auto count = std::fread(&data, 1, sizeof(data), file);
    const bool exact = count == sizeof(data) && std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    if (!exact) return {};
    const auto bounded = [](const char* p, size_t n) {
        for (size_t i = 0; i < n; ++i) if (!p[i]) return std::string(p, i);
        return std::string{};
    };
    return {bounded(data.name, sizeof(data.name)), bounded(data.author, sizeof(data.author)),
            bounded(data.version, sizeof(data.version))};
}

// Bound JPEG dimensions before decoding SD cache entries.
inline bool coverDimensions(const std::uint8_t* bytes, size_t size, unsigned maxEdge = 512) {
    if (size < 4 || bytes[0] != 0xff || bytes[1] != 0xd8) return false;
    for (size_t pos = 2; pos + 3 < size;) {
        if (bytes[pos++] != 0xff) return false;
        while (pos < size && bytes[pos] == 0xff) ++pos;
        if (pos + 2 >= size) return false;
        const auto marker = bytes[pos++];
        if (marker == 0xd9 || marker == 0xda) return false;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        const size_t length = (static_cast<size_t>(bytes[pos]) << 8) | bytes[pos + 1];
        if (length < 2 || length > size - pos) return false;
        const bool dimensions = (marker >= 0xc0 && marker <= 0xcf &&
                                marker != 0xc4 && marker != 0xc8 && marker != 0xcc);
        if (dimensions) {
            if (length < 8) return false;
            const unsigned height = (bytes[pos + 3] << 8) | bytes[pos + 4];
            const unsigned width = (bytes[pos + 5] << 8) | bytes[pos + 6];
            return width && height && width <= maxEdge && height <= maxEdge;
        }
        pos += length;
    }
    return false;
}

inline std::vector<std::uint8_t> cover(std::uint64_t title, const std::string& root = CacheRoot) {
    if (!title) return {};
    auto* file = std::fopen((basePath(title, root) + ".jpg").c_str(), "rb");
    if (!file) return {};
    std::vector<std::uint8_t> data;
    if (!std::fseek(file, 0, SEEK_END)) {
        const long size = std::ftell(file);
        if (size > 0 && static_cast<unsigned long>(size) <= MaxIconBytes && !std::fseek(file, 0, SEEK_SET)) {
            data.resize(static_cast<size_t>(size));
            if (std::fread(data.data(), 1, data.size(), file) != data.size() ||
                !coverDimensions(data.data(), data.size())) data.clear();
        }
    }
    std::fclose(file);
    return data;
}

} // namespace application_label
