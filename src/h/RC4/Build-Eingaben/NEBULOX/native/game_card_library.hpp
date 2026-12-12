#pragma once

#include "sd_paths.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace game_card_library {

using TitleId = std::uint64_t;
inline const char* rootPath() { return nebulox::sd::layout().gameCards; }

struct Metadata {
    std::string name;
    std::string publisher;
    std::string version;
    std::vector<std::uint8_t> cover;
    bool operator==(const Metadata&) const = default;
};

struct Catalog {
    std::vector<TitleId> remembered;
    std::vector<TitleId> forgotten;
};

Catalog catalog(const std::string& root = rootPath());
bool forget(TitleId id, const std::string& root = rootPath());
std::optional<Metadata> read(TitleId id, const std::string& root = rootPath());
bool remember(TitleId id, Metadata metadata, const std::string& root = rootPath());

}
