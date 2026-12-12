#pragma once

#include "flow_motion.hpp"
#include "glass_style.hpp"
#include "pyro_paths.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace themes {

enum class Id { Blue, Eclipse, Aurora, Crimson, Galaxy, NoxiPixel, Noxi3D, Vyra, Kobalt, Lumi, Pyro };
enum class Material { Legacy, Pixel, Enamel, Crystal, Alloy, Organic, Ember };

struct CharacterStyle {
    Material material = Material::Legacy;
    int radius = glass::Radius;
    const char* shortName = "";
    std::array<glass::Color, 4> swatches{};
    float lift = 1;
    float reflection = 1;
};
enum class Rail { Bottom, Left, Right };

struct Box {
    int x, y, w, h;
};

struct Palette {
    glass::Color accent, text, muted, icon;
    glass::Color smoke, metal, shine, shimmer, secondary;
};

struct Layout {
    Box stage, shortcuts, information, start;
    Rail rail;
    flow::Camera camera;
    float pace, detailPace, shimmerStrength;
    float sweepSeconds = .78f;
    bool floatingShortcuts = false;

    constexpr Box shortcut(int index, int count = 6) const {
        if (rail == Rail::Bottom) {
            const int gap = 12;
            const int width = (shortcuts.w - (count + 1) * gap) / count;
            return {shortcuts.x + gap + index * (width + gap), shortcuts.y + 5, width, shortcuts.h - 10};
        }
        constexpr int gap = 7;
        const int height = (shortcuts.h - (count + 1) * gap) / count;
        return {shortcuts.x + 9, shortcuts.y + gap + index * (height + gap), shortcuts.w - 18, height};
    }
};

struct Spec {
    Id id;
    std::string_view slug;
    const char* name;
    const char* background;
    Palette palette;
    Layout layout;
    CharacterStyle style{};

    constexpr bool character() const { return style.material != Material::Legacy; }

    constexpr bool original() const { return id == Id::Blue; }
};

inline constexpr std::array Catalog{
    Spec{Id::Blue, "blue", "Blue Original", nullptr,
         {glass::Accent, glass::Text, glass::Muted, glass::InactiveIcon,
          {3, 14, 24, 255}, {23, 40, 57, 255}, {149, 234, 255, 255}, {164, 241, 255, 255}, {40, 163, 202, 255}},
         {{52, 174, 1176, 368}, {284, 583, 944, 75}, {42, 510, 323, 67}, {42, 593, 224, 62},
          Rail::Bottom, {}, 1, 1, 1}},
    Spec{Id::Eclipse, "eclipse", "Eclipse", "romfs:/themes/eclipse.jpg",
         {{249, 217, 160, 255}, {248, 241, 229, 255}, {193, 175, 151, 255}, {178, 161, 137, 255},
          {15, 12, 13, 255}, {54, 45, 39, 255}, {255, 220, 165, 255}, {255, 230, 183, 255}, {168, 99, 45, 255}},
         {{42, 141, 941, 409}, {999, 146, 238, 403}, {42, 558, 941, 92}, {782, 578, 183, 51},
          Rail::Right, {382, 333, 514, 900, 132, 80, 170, .84f, 1.20f, 11}, .83f, .86f, .89f, .89f}},
    Spec{Id::Aurora, "aurora", "Aurora", "romfs:/themes/aurora.jpg",
         {{132, 251, 224, 255}, {229, 250, 250, 255}, {158, 204, 198, 255}, {148, 196, 204, 255},
          {5, 24, 28, 255}, {19, 61, 62, 255}, {167, 255, 243, 255}, {141, 255, 225, 255}, {45, 167, 169, 255}},
         {{251, 151, 690, 422}, {42, 153, 192, 419}, {955, 201, 282, 339}, {972, 466, 248, 53},
          Rail::Left, {594, 337, 515, 810, 111, 64, 146, .66f, 1.10f, 27}, .91f, 1.02f, .94f, .84f}},
    Spec{Id::Crimson, "crimson", "Crimson", "romfs:/themes/crimson.jpg",
         {{255, 133, 149, 255}, {250, 237, 242, 255}, {200, 166, 175, 255}, {186, 148, 163, 255},
          {19, 10, 17, 255}, {75, 37, 49, 255}, {255, 178, 188, 255}, {255, 139, 156, 255}, {191, 43, 73, 255}},
         {{42, 141, 872, 425}, {42, 579, 1195, 73}, {933, 194, 304, 338}, {952, 461, 266, 51},
          Rail::Bottom, {472, 346, 525, 753, 114, 87, 196, .73f, 1.19f, 54}, 1.27f, 1.22f, 1.00f, .66f}},
    Spec{Id::Galaxy, "galaxy", "Galaxy", "romfs:/themes/galaxy.jpg",
         {{194, 176, 255, 255}, {242, 240, 255, 255}, {181, 175, 214, 255}, {163, 157, 207, 255},
          {13, 11, 31, 255}, {59, 49, 93, 255}, {217, 205, 255, 255}, {214, 190, 255, 255}, {92, 191, 221, 255}},
         {{42, 142, 1196, 406}, {233, 583, 1004, 69}, {423, 544, 434, 45}, {42, 592, 170, 55},
          Rail::Bottom, {640, 331, 516, 660, 142, 115, 231, .92f, 1.19f, 46}, .79f, .76f, 1.00f, .96f, true}},
};

constexpr glass::Color rgb(std::uint32_t color) {
    return {static_cast<std::uint8_t>(color >> 16), static_cast<std::uint8_t>(color >> 8),
            static_cast<std::uint8_t>(color), 255};
}

inline constexpr std::array CharacterCatalog{
    Spec{Id::NoxiPixel, "noxi-pixel", "NØXI Pixel Edition", "romfs:/themes/noxi_pixel.jpg",
         {rgb(0xA3E635), rgb(0xF5FFD9), rgb(0xC0D4A8), rgb(0x82DCC6),
          rgb(0x102A20), rgb(0x224535), rgb(0xFACC15), rgb(0xFACC15), rgb(0x14B8A6)},
         Catalog.front().layout,
         {Material::Pixel, 8, "NØXI Pixel", {rgb(0xA3E635), rgb(0xFACC15), rgb(0x14B8A6), rgb(0x102A20)}, 0, .35f}},
    Spec{Id::Noxi3D, "noxi-3d", "NØXI 3D Edition", "romfs:/themes/noxi_3d.jpg",
         {rgb(0xD4EE73), rgb(0xFFF4CF), rgb(0xD5DDB1), rgb(0xB2DD8D),
          rgb(0x152815), rgb(0x3E602A), rgb(0xFDE047), rgb(0xFFF4CF), rgb(0x16A34A)},
         Catalog.front().layout,
         {Material::Enamel, 27, "NØXI 3D", {rgb(0x84CC16), rgb(0xFDE047), rgb(0x16A34A), rgb(0xFFF4CF)}, 1.4f, 1.25f}},
    Spec{Id::Vyra, "vyra-magic", "VYRA · Magic Edition", "romfs:/themes/vyra_magic.jpg",
         {rgb(0xDFCFFF), rgb(0xF7EEFF), rgb(0xD4C0E5), rgb(0xC4B5FD),
          rgb(0x1D1038), rgb(0x4B306C), rgb(0xD946EF), rgb(0xC4B5FD), rgb(0x8B5CF6)},
         Catalog.front().layout,
         {Material::Crystal, 22, "VYRA", {rgb(0x8B5CF6), rgb(0xD946EF), rgb(0xC4B5FD), rgb(0x1D1038)}, .8f, 1.1f}},
    Spec{Id::Kobalt, "kobalt-cyber", "KØBALT · Cyber Edition", "romfs:/themes/kobalt_cyber.jpg",
         {rgb(0x22D3EE), rgb(0xEFF7FF), rgb(0xB6C7DF), rgb(0xCBD5E1),
          rgb(0x07182F), rgb(0x173052), rgb(0xCBD5E1), rgb(0x22D3EE), rgb(0x2563EB)},
         Catalog.front().layout,
         {Material::Alloy, 12, "KØBALT", {rgb(0x2563EB), rgb(0x22D3EE), rgb(0xCBD5E1), rgb(0x07182F)}, .5f, .85f}},
    Spec{Id::Lumi, "lumi-fantasy", "LUMI · Fantasy Edition", "romfs:/themes/lumi_fantasy.jpg",
         {rgb(0x6EE7B7), rgb(0xE9FFF7), rgb(0xBFDED6), rgb(0x9FEAD6),
          rgb(0x083F42), rgb(0x105356), rgb(0xFBBF24), rgb(0x6EE7B7), rgb(0x2DD4BF)},
         Catalog.front().layout,
         {Material::Organic, 24, "LUMI", {rgb(0x2DD4BF), rgb(0x6EE7B7), rgb(0xFBBF24), rgb(0x083F42)}, 1, .7f}},
    Spec{Id::Pyro, "pyro-crimson-magic", "PYRØ · Crimson Magic", pyro_assets::Wallpaper,
         {rgb(0xFFCF65), rgb(0xFFF4DC), rgb(0xECD2AE), rgb(0xFFCF65),
          rgb(0x200B15), rgb(0x49100E), rgb(0xFFF1B0), rgb(0xFF9A32), rgb(0xFF501B)},
         Catalog.front().layout,
         {Material::Ember, 17, "PYRØ", {rgb(0x49100E), rgb(0xFF501B), rgb(0xFF9A32), rgb(0xFFCF65)}, .75f, .8f}}
};

constexpr int CharacterThumbWidth = 256;
constexpr int CharacterThumbHeight = 144;
constexpr int CharacterAtlasColumns = 3;
constexpr Box characterThumbnail(std::size_t index) {
    return {static_cast<int>(index % CharacterAtlasColumns) * CharacterThumbWidth,
            static_cast<int>(index / CharacterAtlasColumns) * CharacterThumbHeight,
            CharacterThumbWidth, CharacterThumbHeight};
}

inline constexpr const Spec& get(Id id) {
    for (const auto& theme : Catalog) if (theme.id == id) return theme;
    for (const auto& theme : CharacterCatalog) if (theme.id == id) return theme;
    return Catalog.front();
}

inline constexpr std::optional<Id> decode(std::string_view text) {
    constexpr std::string_view Header = "NBLX-THEME/1 ";
    if (!text.starts_with(Header) || !text.ends_with('\n')) return {};
    text.remove_prefix(Header.size());
    text.remove_suffix(1);
    for (const auto& theme : Catalog) if (theme.slug == text) return theme.id;
    for (const auto& theme : CharacterCatalog) if (theme.slug == text) return theme.id;
    return {};
}

struct Focus { int row, column; };

inline constexpr std::optional<Focus> railMove(Rail rail, Focus focus, int dx, int dy,
                                                int selected, bool hasGames, int shortcuts = 6) {
    if (rail == Rail::Bottom) return {};
    const int towardRail = rail == Rail::Left ? -1 : 1;
    if (focus.row == 3) {
        if (dx == -towardRail) return hasGames ? Focus{1, selected} : Focus{2, 0};
        if (dy < 0 && focus.column == 0) return Focus{0, 0};
        if (dy > 0 && focus.column == shortcuts - 1) return Focus{2, 0};
        return Focus{3, std::clamp(focus.column + dy, 0, shortcuts - 1)};
    }
    if (focus.row == 2 && dx) return dx == towardRail ? Focus{3, shortcuts - 1} : focus;
    if (focus.row == 0 && dy > 0 && !hasGames) return Focus{3, 0};
    return {};
}

} // namespace themes
