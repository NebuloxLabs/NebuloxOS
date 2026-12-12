#pragma once

#include "expansion_stats.hpp"
#include <optional>
#include <string_view>

namespace expansion {
struct Collection {
    std::string name;
    std::vector<TitleId> games;
};
using Collections = std::vector<Collection>;
inline constexpr size_t MaxCollections = 64;
inline constexpr size_t MaxCollectionRefs = 8192;
inline constexpr size_t CollectionFileLimit = 160 * 1024;
bool validCollectionName(std::string_view name);
std::optional<Collections> decodeCollections(std::string_view bytes);
std::optional<std::string> encodeCollections(const Collections& collections);
std::optional<Collections> loadCollections(const std::string& path);
bool saveCollections(const std::string& path, const Collections& collections);
} // namespace expansion
