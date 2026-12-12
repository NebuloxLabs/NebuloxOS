#pragma once

#include "theme_model.hpp"

namespace themes::center {
inline constexpr std::array CharacterOrder{Id::NoxiPixel, Id::Noxi3D, Id::Lumi, Id::Vyra, Id::Kobalt, Id::Pyro};

constexpr std::size_t count(bool original) { return original ? Catalog.size() : CharacterOrder.size(); }

constexpr Id theme(bool original, std::size_t column) {
    return original ? Catalog[column].id : CharacterOrder[column];
}

constexpr int column(bool original, Id id) {
    for (std::size_t i = 0; i < count(original); ++i)
        if (theme(original, i) == id) return static_cast<int>(i) + 1;
    return 1;
}

constexpr Box title(int x) { return {x, 99, 446, 34}; }
constexpr Box tvSize(int x) { return {x + 474, 96, 330, 42}; }
constexpr Box category(int x) { return {x + 169, 141, 315, 32}; }
constexpr Box active(int x) { return {x + 506, 146, 298, 26}; }
constexpr Box tile(int x, int column, bool original) {
    return original ? Box{x + column * 162, 181, 150, 114} : Box{x + column * 135, 181, 126, 114};
}
constexpr Box image(Box tile, bool original) {
    return original ? Box{tile.x + 11, tile.y + 7, 128, 72} : Box{tile.x + 7, tile.y + 12, 112, 63};
}
} // namespace themes::center
