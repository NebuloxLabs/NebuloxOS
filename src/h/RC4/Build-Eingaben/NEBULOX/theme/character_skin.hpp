#pragma once

#include "theme_model.hpp"

namespace themes {

inline float characterDistance(float x, float y, float width, float height, const CharacterStyle& style) {
    if (style.material == Material::Pixel) {
        const float dx = std::min(x, width - x), dy = std::min(y, height - y);
        return std::max({-dx, -dy, (std::min(dx, dy) < 4 ? 8.0f : 4.0f) - std::max(dx, dy)});
    }
    if (style.material == Material::Alloy || style.material == Material::Crystal) {
        const float dx = std::min(x, width - x), dy = std::min(y, height - y);
        return std::max({-dx, -dy, (style.radius - dx - dy) * .707f});
    }
    if (style.material == Material::Ember) {
        const float dx = std::min(x, width - x), dy = std::min(y, height - y);
        const float flare = std::max(0.f, 1.f - std::abs(dy - 6.f) / 6.f);
        return std::max({-dx, -dy, (17.f - dx - dy) * .70f, (4.f * flare - dx)});
    }
    return glass::roundedDistance(x, y, width, height, style.radius);
}

inline glass::Color characterSkin(int x, int y, bool focus, bool polished, bool header, const Spec& spec) {
    constexpr int width = glass::SkinWidth - 2 * glass::Feather;
    constexpr int height = glass::SkinHeight - 2 * glass::Feather;
    const auto& p = spec.palette;
    const auto material = spec.style.material;
    const float px = x + .5f - glass::Feather, py = y + .5f - glass::Feather;
    const float d = characterDistance(px, py, width, height, spec.style);
    const auto blend = [](glass::Color a, glass::Color b, float weight, float alpha) {
        const auto channel = [weight](auto lo, auto hi) { return glass::byte(std::lerp(lo, hi, weight)); };
        return glass::Color{channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), glass::byte(alpha)};
    };
    if (d > 0) {
        if (!polished || d >= glass::Feather) return {};
        const float feather = 1 - d / glass::Feather;
        if (focus) return blend(p.accent, p.shine, .3f, 85 * feather * feather);
        return {0, 0, 0, glass::byte(85 * feather * feather)};
    }
    const float t = std::clamp(py / height, 0.0f, 1.0f);
    if (material == Material::Ember) {
        const float depth = -d;
        const float phase = std::fmod(std::max(0.f, px + .85f * py), 29.f);
        const float spark = std::max(0.f, 1.f - std::abs(phase - 8.f) / 5.f);
        const float flare = std::max(0.f, 1.f - std::abs(phase - 13.f) / 9.f);
        if (focus) {
            if (depth < 2.5f) return blend(p.accent, p.shine, .49f + .44f * spark, 252);
            return blend(p.secondary, p.shine, .45f + .45f * flare,
                         24.f + (45.f + 44.f * spark) * std::max(0.f, 1.f - depth / 10.f));
        }
        if (depth < 1.55f)
            return blend(p.secondary, p.accent, .43f + .46f * spark, 250);
        if (polished && depth < 3.5f + 2.f * flare)
            return blend(p.metal, p.shimmer, .23f + .27f * flare, 246);
        const float gloss = (polished ? .29f + .59f * (1.f - t) * (1.f - t) : .46f);
        return blend(p.smoke, p.metal, gloss, header ? 253.f : 248.f);
    }
    if (focus && d > -2.3f) return blend(p.accent, p.shine, 1 - t, 236);
    if (focus) {
        const bool marker = material == Material::Pixel && d > -5 && (y / 5 + x / 5) % 4 == 0;
        return blend(p.accent, p.shine, t, marker ? 160 : 25 + 32 * (1 - t));
    }

    float sheen = .8f - .54f * t;
    float alpha = header ? 250 : 246;
    switch (material) {
        case Material::Pixel: sheen = t < .17f ? .95f : (t < .56f ? .54f : .23f); break;
        case Material::Enamel: sheen = .25f + .74f * std::pow(1 - t, 2.2f); break;
        case Material::Crystal: sheen = .2f + .5f * (1 - t) + .21f * std::max(0.f, 1 - std::abs(px - py * .72f) / 25); alpha -= 18; break;
        case Material::Alloy: sheen = t < .45f ? .88f - t * .8f : .26f + .5f * t; break;
        case Material::Organic: sheen = .3f + .62f * (1 - t * t); alpha -= 9; break;
        case Material::Ember: case Material::Legacy: break;
    }
    if (d > -1.6f) return blend(p.metal, material == Material::Alloy ? p.shine : p.secondary, .50f, 250);
    if (polished && d > -3.1f && t < .30f) sheen = std::min(1.0f, sheen + .35f);
    return blend(p.smoke, p.metal, polished ? sheen : .48f, alpha);
}

} // namespace themes
