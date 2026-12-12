#include "theme_preview.hpp"

#include <array>

namespace themes {
namespace {
SDL_Color color(glass::Color c) { return {c.r, c.g, c.b, c.a}; }

void quad(SDL_Renderer* renderer, const flow::Quad& points, SDL_Color top, SDL_Color bottom) {
    SDL_Vertex v[4]{};
    for (std::size_t i = 0; i < 4; ++i) v[i] = {{points[i].x, points[i].y}, i < 2 ? top : bottom, {}};
    constexpr int triangles[]{0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, v, 4, triangles, 6);
}

struct Miniature {
    SDL_Renderer* renderer;
    SDL_Rect space;
    flow::Point project(flow::Point p) const {
        return {space.x + p.x * space.w / 1280.0f, space.y + p.y * space.h / 720.0f};
    }
    SDL_Rect rectangle(Box b) const {
        const auto p = project({static_cast<float>(b.x), static_cast<float>(b.y)});
        return {static_cast<int>(p.x), static_cast<int>(p.y),
                std::max(1, b.w * space.w / 1280), std::max(1, b.h * space.h / 720)};
    }
    void fill(Box b, SDL_Color shade) const {
        const auto box = rectangle(b);
        SDL_SetRenderDrawColor(renderer, shade.r, shade.g, shade.b, shade.a);
        SDL_RenderFillRect(renderer, &box);
    }
    void face(flow::Quad points, SDL_Color top, SDL_Color bottom) const {
        for (auto& p : points) p = project(p);
        quad(renderer, points, top, bottom);
    }
};
} // namespace

void drawPreview(SDL_Renderer* renderer, SDL_Texture* atlas, const Spec& theme, SDL_Rect box) {
    const Miniature miniature{renderer, box};
    const auto source = theme.character() ? characterThumbnail(static_cast<int>(theme.id) - static_cast<int>(Id::NoxiPixel))
                                          : Box{144 * static_cast<int>(theme.id), 0, 144, 81};
    const SDL_Rect background{source.x, source.y, source.w, source.h};
    const auto rim = color(theme.palette.accent);
    auto smoke = color(theme.palette.smoke);
    auto metal = color(theme.palette.metal);
    auto shine = color(theme.palette.shine);
    if (atlas) SDL_RenderCopy(renderer, atlas, theme.id == Id::Pyro ? nullptr : &background, &box);
    else miniature.fill({0, 0, 1280, 720}, smoke);
    if (theme.character()) {
        auto mood = smoke;
        mood.a = 74;
        miniature.fill({0, 0, 1280, 720}, mood);
    }
    const auto& layout = theme.layout;

    SDL_Rect previous{};
    const bool clipped = SDL_RenderIsClipEnabled(renderer);
    SDL_RenderGetClipRect(renderer, &previous);
    auto stage = miniature.rectangle(layout.stage);
    if (!clipped || SDL_IntersectRect(&stage, &previous, &stage)) {
        SDL_RenderSetClipRect(renderer, &stage);
        constexpr float poses[]{-2.1f, 2.1f, -1.1f, 1.1f, 0};
        for (float offset : poses) {
            const auto pose = theme.original() ? flow::CasePose(offset) : flow::CasePose(layout.camera, offset);
            const auto front = pose.face(-125, -147, 125, 147, -12);
            const auto back = pose.face(-125, -147, 125, 147, 16);
            const bool side = pose.leftSpineFacesCamera();
            const int top = side ? 0 : 1, bottom = side ? 3 : 2;
            miniature.face({front[top], back[top], back[bottom], front[bottom]}, metal, smoke);
            miniature.face(front, offset == 0 ? rim : metal, smoke);
            auto artTop = shine;
            artTop.a = offset == 0 ? 224 : 136;
            miniature.face(pose.face(-111, -126, 111, 94, -12), artTop, metal);
            miniature.face({pose.project(-111, 55, -12), pose.project(19, -91, -12),
                            pose.project(111, 17, -12), pose.project(111, 94, -12)}, metal, smoke);
        }
    }
    SDL_RenderSetClipRect(renderer, clipped ? &previous : nullptr);

    smoke.a = 206;
    miniature.fill(layout.information, {smoke.r, smoke.g, smoke.b, 140});
    if (!layout.floatingShortcuts) miniature.fill(layout.shortcuts, smoke);
    for (int i = 0; i < 6; ++i) {
        const auto tile = layout.shortcut(i);
        miniature.fill(tile, metal);
        miniature.fill({tile.x + tile.w / 2 - 9, tile.y + tile.h / 2 - 6, 18, 12}, i == 0 ? rim : shine);
    }
    miniature.fill(layout.start, metal);
    if (theme.character()) {
        for (int i = 0; i < 6; ++i) {
            const auto tile = layout.shortcut(i);
            miniature.fill({tile.x + 7, tile.y + 3, tile.w - 14, 3}, i == 0 ? rim : shine);
        }
    }
    miniature.fill({layout.start.x + 14, layout.start.y + layout.start.h / 2 - 4, 34, 8}, rim);
    miniature.fill({42, 93, 151, 12}, shine);
    miniature.fill({1090, 34, 138, 8}, metal);
}

void drawCharacterLight(SDL_Renderer* renderer, const Spec& theme, float time) {
    const auto material = theme.style.material;
    auto color = theme.palette.shine;
    color.a = 54;
    if (material == Material::Alloy) {
        const int offset = static_cast<int>(132.0f * std::sin(time * .48f));
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 37);
        SDL_RenderDrawLine(renderer, 70 + offset, 147, 484 + offset, 147);
        SDL_RenderDrawLine(renderer, 760 - offset, 552, 1100 - offset, 552);
        return;
    }
    const bool crystal = material == Material::Crystal;
    const bool pixel = material == Material::Pixel;
    const bool ember = material == Material::Ember;
    const int count = (crystal || pixel || ember) ? 8 : 4;
    for (int i = 0; i < count; ++i) {
        const float phase = time * (.75f + .13f * i) + .96f * i;
        const int x = 68 + (i * 197 + 107) % 1140 + static_cast<int>(15 * std::sin(phase * .73f));
        const int y = ember ? 126 + (i * 73 + 19) % 435 - static_cast<int>(11 * std::sin(phase)) :
            116 + (i * 73 + 19) % 430 + static_cast<int>(18 * std::cos(phase));
        const auto opacity = glass::byte(19 + 21 * (1.0f + std::sin(phase)));
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, opacity);
        if (crystal) {
            SDL_RenderDrawLine(renderer, x - 4, y, x + 4, y);
            SDL_RenderDrawLine(renderer, x, y - 4, x, y + 4);
        } else if (ember) {
            SDL_RenderDrawLine(renderer, x, y, x + 1, y - 2);
            if (i % 3 == 0) SDL_RenderDrawLine(renderer, x - 1, y - 1, x + 2, y - 1);
        } else {
            const int size = pixel ? 4 : 2;
            const SDL_Rect dot{pixel ? x / 4 * 4 : x, pixel ? y / 4 * 4 : y, size, size};
            SDL_RenderFillRect(renderer, &dot);
        }
    }
}

void drawAuroraLight(SDL_Renderer* renderer, float time) {
    const float y = 208 + std::sin(time * 0.38f) * 23;
    const SDL_Color clear{79, 222, 201, 0};
    const SDL_Color lit{79, 222, 201, 22};
    const SDL_Vertex glow[]{
        {{155, y + 123}, clear, {}}, {{660, y}, lit, {}}, {{1203, y - 60}, clear, {}},
        {{619, y - 88}, clear, {}}, {{760, y + 67}, clear, {}}
    };
    constexpr int indices[]{0, 3, 1, 1, 3, 2, 0, 1, 4, 1, 2, 4};
    SDL_RenderGeometry(renderer, nullptr, glow, 5, indices, 12);
}
} // namespace themes
