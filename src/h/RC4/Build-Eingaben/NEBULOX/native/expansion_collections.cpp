#include "expansion_collections.hpp"
#include "expansion_files.hpp"
#include <charconv>
#include <set>

namespace expansion {
namespace {
constexpr std::string_view Header = "NBX-COLLECTIONS/1\n";
}

bool validCollectionName(std::string_view name) {
    return !name.empty() && name.size() <= 96 && name.find_first_not_of(' ') != name.npos &&
           std::ranges::none_of(name, [](unsigned char c) { return c < 32 || c == 127; });
}

std::optional<Collections> decodeCollections(std::string_view bytes) {
    if (bytes.size() > CollectionFileLimit || !bytes.starts_with(Header)) return std::nullopt;
    bytes.remove_prefix(Header.size());
    Collections result;
    std::set<std::string> names;
    std::set<TitleId> current;
    size_t references = 0;
    while (!bytes.empty()) {
        const auto newline = bytes.find('\n');
        if (newline == bytes.npos) return std::nullopt;
        const auto line = bytes.substr(0, newline);
        bytes.remove_prefix(newline + 1);
        if (line.starts_with("C:")) {
            const auto name = line.substr(2);
            if (result.size() == MaxCollections || !validCollectionName(name) || !names.emplace(name).second)
                return std::nullopt;
            current.clear();
            result.push_back({std::string(name), {}});
            continue;
        }
        if (result.empty() || line.size() != 18 || !line.starts_with("G:") ||
            ++references > MaxCollectionRefs) return std::nullopt;
        TitleId id{};
        const auto parsed = std::from_chars(line.data() + 2, line.data() + line.size(), id, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != line.data() + line.size() || !id ||
            !current.insert(id).second) return std::nullopt;
        result.back().games.push_back(id);
    }
    return result;
}

std::optional<std::string> encodeCollections(const Collections& collections) {
    if (collections.size() > MaxCollections) return std::nullopt;
    std::string bytes(Header);
    size_t count = 0;
    for (const auto& collection : collections) {
        if (!validCollectionName(collection.name) || collection.games.size() > MaxCollectionRefs - count)
            return std::nullopt;
        count += collection.games.size();
        bytes += "C:" + collection.name + '\n';
        for (const auto game : collection.games) {
            char line[20];
            std::snprintf(line, sizeof(line), "G:%016llX\n", static_cast<unsigned long long>(game));
            bytes += line;
        }
    }
    return decodeCollections(bytes) ? std::optional(std::move(bytes)) : std::nullopt;
}

std::optional<Collections> loadCollections(const std::string& path) {
    std::string bytes;
    const auto primary = readFile(path, bytes, CollectionFileLimit);
    if (primary == ReadFile::Valid) {
        if (auto read = decodeCollections(bytes)) return read;
    }
    const auto previous = readFile(path + ".previous", bytes, CollectionFileLimit);
    if (previous == ReadFile::Valid) return decodeCollections(bytes);
    if (primary == ReadFile::Missing && previous == ReadFile::Missing) return Collections{};
    return std::nullopt;
}

bool saveCollections(const std::string& path, const Collections& collections) {
    const auto bytes = encodeCollections(collections);
    if (!bytes) return false;
    std::string primary;
    const auto status = readFile(path, primary, CollectionFileLimit);
    return publishFile(path, *bytes, status == ReadFile::Invalid ||
                       (status == ReadFile::Valid && !decodeCollections(primary)));
}
} // namespace expansion
