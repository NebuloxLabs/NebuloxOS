#include "coverflow.hpp"
#include "graphics.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr float Front = home_case::Front;
constexpr float Back = 16;

SDL_Color rgba(SDL_Color color, float opacity) {
    color.a = static_cast<Uint8>(std::clamp(opacity, 0.0f, 1.0f) * color.a);
    return color;
}

SDL_Vertex vertex(flow::Point point, SDL_Color color, float u = 0, float v = 0) {
    return {{point.x, point.y}, color, {u, v}};
}

void fill(SDL_Renderer* renderer, const flow::Quad& quad, SDL_Color top, SDL_Color bottom) {
    const SDL_Vertex vertices[]{vertex(quad[0], top), vertex(quad[1], top),
                                vertex(quad[2], bottom), vertex(quad[3], bottom)};
    constexpr int indices[]{0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, vertices, 4, indices, 6);
}

// Subdivide the face to limit the affine UV error of SDL's 2D triangles.
void plate(SDL_Renderer* renderer, const flow::CasePose& pose, float w, float h,
           float radius, SDL_Color upper, SDL_Color lower) {
    if (radius <= 0) {
        fill(renderer, pose.face(-w, -h, w, h, Front), upper, lower);
        return;
    }
    constexpr int Steps = glass::ArcSteps;
    constexpr int Rim = 4 * Steps;
    std::array<SDL_Vertex, Rim + 1> vertices{};
    std::array<int, Rim * 3> indices{};
    const auto color = [&](float y) {
        const float t = (y + h) / (2 * h);
        const auto channel = [t](Uint8 a, Uint8 b) { return static_cast<Uint8>(std::lerp(a, b, t)); };
        return SDL_Color{channel(upper.r, lower.r), channel(upper.g, lower.g),
                         channel(upper.b, lower.b), channel(upper.a, lower.a)};
    };
    vertices[0] = vertex(pose.project(0, 0, Front), color(0));
    for (int corner = 0; corner < 4; ++corner) {
        const float cx = (corner == 0 || corner == 1 ? 1 : -1) * (w - radius);
        const float cy = (corner == 1 || corner == 2 ? 1 : -1) * (h - radius);
        for (int point = 0; point < Steps; ++point) {
            const auto [dx, dy] = glass::cornerOffset(corner, point);
            const float x = cx + radius * dx;
            const float y = cy + radius * dy;
            const int i = corner * Steps + point;
            vertices[i + 1] = vertex(pose.project(x, y, Front), color(y));
            indices[3 * i] = 0;
            indices[3 * i + 1] = i + 1;
            indices[3 * i + 2] = (i + 1) % Rim + 1;
        }
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), vertices.size(), indices.data(), indices.size());
}

void shell(SDL_Renderer* renderer, const flow::CasePose& pose, const cover::Outline& outline, float opacity,
           const themes::Palette* palette) {
    constexpr size_t perimeter = std::tuple_size_v<cover::Outline>;
    std::array<flow::Point, perimeter> near{}, far{};
    for (size_t i = 0; i < perimeter; ++i) {
        const auto p = outline[i];
        near[i] = pose.project(p.x, p.y, Front);
        far[i] = pose.project(p.x, p.y, Back);
    }
    std::array<SDL_Vertex, 4 * perimeter> vertices{};
    std::array<int, 6 * perimeter> indices{};
    int faces = 0;
    for (size_t i = 0; i < perimeter; ++i) {
        const size_t j = (i + 1) % perimeter;
        const auto a = near[i], b = far[i], c = near[j];
        if ((b.x - a.x) * (c.y - a.y) <= (b.y - a.y) * (c.x - a.x)) continue;
        const int v = 4 * faces;
        const auto light = [&](size_t k, bool edge) {
            const float height = (outline[k].y + home_case::HalfHeight) / (2 * home_case::HalfHeight);
            if (palette) {
                const auto top = edge ? palette->metal : palette->smoke;
                const float f = 1 - height * .74f;
                return rgba({glass::byte(top.r * f), glass::byte(top.g * f), glass::byte(top.b * f), 255}, opacity);
            }
            return rgba({glass::byte(std::lerp(edge ? 55 : 29, 7, height)),
                         glass::byte(std::lerp(edge ? 81 : 49, 16, height)),
                         glass::byte(std::lerp(edge ? 105 : 70, 29, height)), 255}, opacity);
        };
        vertices[v] = vertex(a, light(i, true));
        vertices[v + 1] = vertex(b, light(i, false));
        vertices[v + 2] = vertex(far[j], light(j, false));
        vertices[v + 3] = vertex(c, light(j, true));
        const int quad[]{v, v + 1, v + 2, v, v + 2, v + 3};
        std::copy_n(quad, 6, indices.data() + 6 * faces++);
    }
    if (faces) SDL_RenderGeometry(renderer, nullptr, vertices.data(), faces * 4, indices.data(), faces * 6);
}

void sweepCover(SDL_Renderer* renderer, const flow::CasePose& pose, const cover::Outline& outline,
                polish::Light light, float opacity, const themes::Palette* palette) {
    constexpr size_t capacity = cover::Polygon{}.points.size();
    std::array<SDL_Vertex, 3 * capacity> vertices{};
    std::array<int, 9 * (capacity - 2)> indices{};
    int vertexCount = 0, indexCount = 0;
    const float center = std::lerp(-193.0f, 193.0f, polish::ease(light.phase));
    const float edges[]{center - 26, center - 7, center + 2, center + 15};
    constexpr float alpha[]{0, 0.68f, 1, 0};
    for (int band = 0; band < 3; ++band) {
        const auto polygon = cover::band(outline, edges[band], edges[band + 1]);
        if (polygon.count < 3) continue;
        for (int i = 0; i < polygon.count; ++i) {
            const auto p = polygon.points[i];
            const float t = (cover::diagonal(p) - edges[band]) / (edges[band + 1] - edges[band]);
            const auto a = glass::byte(116 * light.opacity * opacity * std::lerp(alpha[band], alpha[band + 1], t));
            auto hue = palette ? uiColor(band == 0 ? palette->secondary : palette->shimmer) : SDL_Color{221, 249, 255, 255};
            hue.a = a;
            vertices[vertexCount + i] = vertex(pose.project(p.x, p.y, Front), hue);
        }
        for (int i = 1; i + 1 < polygon.count; ++i) {
            indices[indexCount++] = vertexCount;
            indices[indexCount++] = vertexCount + i;
            indices[indexCount++] = vertexCount + i + 1;
        }
        vertexCount += polygon.count;
    }
    if (vertexCount) SDL_RenderGeometry(renderer, nullptr, vertices.data(), vertexCount, indices.data(), indexCount);
}
SDL_Color mix(SDL_Color from, SDL_Color to, float amount) {
    const auto blend = [amount](Uint8 a, Uint8 b) { return glass::byte(std::lerp(a, b, amount)); };
    return {blend(from.r, to.r), blend(from.g, to.g), blend(from.b, to.b), blend(from.a, to.a)};
}

void printOnCase(SDL_Renderer* renderer, const flow::CasePose& pose, SDL_Texture* texture,
                 const home_case::Print& print, SDL_Color tint, int strips, bool reflection, float floorY) {
    constexpr int MaxStrips = 8;
    std::array<SDL_Vertex, 2 * (MaxStrips + 1)> vertices{};
    std::array<int, 6 * MaxStrips> indices{};
    for (int column = 0; column <= strips; ++column) {
        const float u = static_cast<float>(column) / strips;
        const float x = std::lerp(-print.halfWidth, print.halfWidth, u);
        const auto upper = pose.project(x, print.top, home_case::Front);
        const auto lower = pose.project(x, print.bottom, home_case::Front);
        const int i = 2 * column;
        if (reflection) {
            const auto edge = pose.project(x, print.bottom, home_case::Front);
            const auto center = pose.project(0, print.bottom, home_case::Front);
            const float floor = floorY + (edge.y - center.y) * .25f;
            const float length = (lower.y - upper.y) * .22f;
            const float lateralFade = std::clamp(std::min(u, 1 - u) * 5, .30f, 1.0f);
            vertices[i] = vertex({std::lerp(lower.x, upper.x, .28f), floor + length}, rgba(tint, 0), u, 0);
            vertices[i + 1] = vertex({lower.x, floor}, rgba(tint, lateralFade), u, 1);
        } else {
            // The sleeve outside the print uses the case material, with no sampled artwork.
            vertices[i] = vertex(upper, tint, u, 0);
            vertices[i + 1] = vertex(lower, tint, u, 1);
        }
        if (column == strips) continue;
        const int quad[]{i, i + 2, i + 3, i, i + 3, i + 1};
        std::copy_n(quad, 6, indices.data() + 6 * column);
    }
    SDL_RenderGeometry(renderer, texture, vertices.data(), 2 * (strips + 1), indices.data(), 6 * strips);
}

void glazeCase(SDL_Renderer* renderer, const flow::CasePose& pose, const cover::Outline& outline,
               SDL_Color tint, bool reduced) {
    const float from = -180;
    const float to = reduced ? -83 : -43;
    const auto shape = cover::band(outline, from, to);
    std::array<SDL_Vertex, cover::Polygon{}.points.size()> vertices{};
    std::array<int, 3 * (cover::Polygon{}.points.size() - 2)> indices{};
    for (int i = 0; i < shape.count; ++i) {
        const auto point = shape.points[i];
        const auto fade = (to - cover::diagonal(point)) / (to - from);
        vertices[i] = vertex(pose.project(point.x, point.y, home_case::Front), rgba(tint, fade));
        if (i >= 2) {
            indices[(i - 2) * 3 + 1] = i - 1;
            indices[(i - 2) * 3 + 2] = i;
        }
    }
    if (shape.count >= 3)
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), shape.count, indices.data(), 3 * (shape.count - 2));
}
} // namespace

Coverflow::Coverflow(SDL_Renderer* renderer) : renderer_(renderer) {}

void Coverflow::setStyle(bool reflections, int rounding, int shadows, int pace) {
    reflections_ = reflections;
    shadows_ = shadows / 100.0f;
    pace_ = pace / 100.0f;
    rounding_ = rounding;
}

SDL_Rect Coverflow::stage() const {
    const auto box = theme_->layout.stage;
    return {box.x, box.y, box.w, box.h};
}

flow::CasePose Coverflow::pose(float offset, float lift, float dock, float slide) const {
    auto projected = theme_->original() ? flow::CasePose(offset, lift, dock, slide) :
                     flow::CasePose(theme_->layout.camera, offset, lift, dock, slide);
    if (homeScale_ != 1) projected.scale(std::lerp(homeScale_, 1.0f, lift));
    return projected;
}

void Coverflow::placeFromTouch(float position, float velocity, int count) {
    homeSlide_.place(position, velocity, count);
    position_ = homeSlide_.position();
}

void Coverflow::update(Library& library, int selected, float seconds, std::optional<float> touch) {
    budget_.observe(seconds);
    const float elapsed = seconds * pace_ * theme_->layout.pace;
    if (touch) placeFromTouch(*touch, 0.0f, library.count());
    else {
        position_ = flow::advance(position_, selected, elapsed);
        homeSlide_.advance(selected, library.count(), elapsed);
    }
    const int center = static_cast<int>(std::lround(position_));
    library.updateVisible(center, selected);
}

void Coverflow::shade(float x, float y, float width, float height, SDL_Color color) const {
    constexpr int Segments = 20;
    std::array<SDL_Vertex, Segments + 2> fan{};
    std::array<int, Segments * 3> indices{};
    constexpr float Tau = 6.2831853f;
    fan[0] = vertex({x, y}, color);
    color.a = 0;
    const int segments = budget_.reduced() ? 10 : Segments;
    for (int segment = 0; segment <= segments; ++segment) {
        const float angle = segment * (Tau / segments);
        fan[segment + 1] = vertex({x + width * std::cos(angle), y + height * std::sin(angle)}, color);
        if (segment == segments) break;
        indices[3 * segment + 1] = segment + 1;
        indices[3 * segment + 2] = segment + 2;
    }
    SDL_RenderGeometry(renderer_, nullptr, fan.data(), segments + 2, indices.data(), segments * 3);
}

void Coverflow::background(const Title* selected, float seconds) {
    const auto color = selected ? selected->ambient : SDL_Color{24, 102, 137, 255};
    const std::array<float, 3> target{static_cast<float>(color.r), static_cast<float>(color.g),
                                      static_cast<float>(color.b)};
    const float blend = -std::expm1(-5.5f * std::clamp(seconds, 0.0f, 0.1f));
    for (size_t channel = 0; channel < ambient_.size(); ++channel)
        ambient_[channel] += (target[channel] - ambient_[channel]) * blend;
    if (!theme_->original()) {
        const auto& camera = theme_->layout.camera;
        const auto tint = uiColor(theme_->palette.secondary);
        shade(camera.centerX, camera.centerY, 545, 350,
              {glass::byte(.63f * tint.r + .37f * ambient_[0]), glass::byte(.63f * tint.g + .37f * ambient_[1]),
               glass::byte(.63f * tint.b + .37f * ambient_[2]), 43});
        if (!budget_.reduced()) shade(camera.centerX, camera.floorY, 465, 75, rgba(tint, .16f));
        return;
    }
    shade(640, 308, 645, 410, {static_cast<Uint8>(ambient_[0]), static_cast<Uint8>(ambient_[1]),
                               static_cast<Uint8>(ambient_[2]), 36});
    shade(640, flow::FloorY, 620, 96, {24, 63, 85, 28});
}

flow::Quad Coverflow::drawCase(const flow::CasePose& pose, const Title* title, float sharpness,
                         float opacity, polish::Light sweep, float strength, float floor) const {
    const auto& palette = theme_->palette;
    const auto base = uiColor(palette.smoke);
    const auto metal = uiColor(palette.metal);
    const auto ambient = title ? title->ambient : metal;
    const auto ink = mix(metal, ambient, .44f);
    const auto shine = uiColor(palette.shine);
    auto* texture = title ? title->cover : nullptr;
    int artWidth = 0, artHeight = 0;
    if (texture && SDL_QueryTexture(texture, nullptr, nullptr, &artWidth, &artHeight) < 0) texture = nullptr;
    const auto print = home_case::fitPrint(artWidth, artHeight);
    const auto width = texture ? print.halfWidth + home_case::PrintRim : home_case::HalfWidth;
    const auto height = texture ? print.bottom + home_case::PrintRim : home_case::HalfHeight;
    const float radius = std::min({rounding_ * .5f, width, height});
    const auto outline = cover::outline(width, height, 0, radius);
    const auto quad = pose.face(-width, -height, width, height, home_case::Front);
    const auto bottom = pose.project(0, height, home_case::Front);
    const float floorY = pose.floor() + (bottom.y - pose.project(0, home_case::HalfHeight, home_case::Front).y) * .8f;
    const bool reduced = budget_.reduced();
    const float faceLight = std::lerp(.57f, 1.0f, sharpness);
    const float screenWidth = quad[2].x - quad[3].x;

    if (shadows_ > 0)
        shade(bottom.x, floorY + 4, screenWidth * .73f, 23,
              rgba({1, 4, 10, 132}, opacity * shadows_ * (.55f + .45f * sharpness)));
    if (texture && floor > 0 && reflections_ && homeReflections_ > 0 && (!reduced || sharpness > .82f)) {
        auto tint = mix(shine, SDL_Color{184, 194, 210, 255}, .70f);
        tint.a = glass::byte(46 * (.22f + .78f * sharpness));
        printOnCase(renderer_, pose, texture, print, rgba(tint, opacity * floor * homeReflections_), 3, true, floorY);
    }

    shell(renderer_, pose, outline, opacity, &palette);
    const auto edge = mix(ink, shine, .24f + .20f * sharpness);
    plate(renderer_, pose, width, height, radius,
          rgba(edge, opacity), rgba(mix(base, ink, .30f), opacity));
    plate(renderer_, pose, width - 1.7f, height - 1.7f, std::max(0.0f, radius - 1.7f),
          rgba(mix(base, ink, .91f * faceLight), opacity), rgba(mix(base, ink, .43f * faceLight), opacity));

    if (texture) {
        const auto light = glass::byte(255 * faceLight);
        const int strips = sharpness > .98f ? 1 : (reduced ? 4 : 8);
        printOnCase(renderer_, pose, texture, print, rgba({light, light, light, 255}, opacity), strips, false, floorY);
    }
    if (reflections_ && (!reduced || sharpness > .7f)) {
        auto glaze = mix(shine, SDL_Color{238, 245, 255, 255}, .76f);
        glaze.a = glass::byte(29 + 24 * sharpness);
        glazeCase(renderer_, pose, outline, rgba(glaze, opacity), reduced);
    }
    if (sweep.opacity > 0)
        sweepCover(renderer_, pose, outline, sweep, opacity * strength * theme_->layout.shimmerStrength * .75f,
                   &palette);
    return quad;
}
CoverHits Coverflow::draw(const Library& library, bool focused, int selected, polish::Light sweep, float strength) const {
    const float range = budget_.reduced() ? flow::ReducedRange : flow::FullRange;
    CoverHits hits;
    const auto frame = stage();
    SDL_RenderSetClipRect(renderer_, &frame);
    const float position = homeSlide_.position();
    flow::forVisible(position, library.count(), range, [&](int index, float offset) {
        const auto casePose = pose(offset);
        const float opacity = flow::smooth((range - std::abs(offset)) / .57f);
        const float sharpness = std::exp(-1.9f * std::abs(offset));
        const auto face = drawCase(casePose, library.cached(index), sharpness, opacity,
                                   focused && index == selected ? sweep : polish::Light{}, strength);
        if (opacity > .32f) hits.items[hits.count++] = {index, face};
    });
    SDL_RenderSetClipRect(renderer_, nullptr);
    return hits;
}

void Coverflow::drawDetail(const Library& library, int selected, const flow::DetailPose& detail,
                           polish::Light sweep, float strength) const {
    const float range = budget_.reduced() ? flow::ReducedRange : flow::FullRange;
    // At the handoff both views use the displayed HOME position, even during a fast scroll.
    const float position = std::lerp(homeSlide_.position(), position_, detail.lift);
    if (detail.remainingCases > 0) {
        const auto frame = stage();
        SDL_RenderSetClipRect(renderer_, &frame);
        flow::forVisible(position, library.count(), range, [&](int index, float offset) {
            if (index == selected) return;
            const float slide = (index < selected ? -155 : 155) * (1.0f - detail.remainingCases);
            const float opacity = flow::smooth((range - std::abs(offset)) / .57f) * detail.remainingCases;
            const float sharpness = std::exp(-1.9f * std::abs(offset));
            drawCase(pose(offset, 0, 0, slide), library.cached(index), sharpness, opacity, {}, 0,
                     detail.remainingCases);
        });
        SDL_RenderSetClipRect(renderer_, nullptr);
    }

    const float offset = selected - position;
    const float sharpness = std::exp(-1.9f * std::abs(offset));
    drawCase(pose(offset, detail.lift, detail.dock), library.cached(selected),
             std::lerp(sharpness, 1.0f, detail.lift), 1, sweep, strength, detail.remainingCases);
}
