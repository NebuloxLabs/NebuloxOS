#include "graphics.hpp"
#include "character_skin.hpp"
#include "fallback_font.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <memory>
#include <limits>
#include <vector>
#include <SDL_image.h>

namespace {
SDL_Texture* makePanelSkin(SDL_Renderer* renderer, bool focus, bool polished, bool header = false,
                           const themes::Palette* palette = nullptr, const themes::Spec* character = nullptr) {
    auto* surface = SDL_CreateRGBSurfaceWithFormat(0, glass::SkinWidth, glass::SkinHeight, 32,
                                                   SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    for (int y = 0; y < glass::SkinHeight; ++y) {
        auto* pixels = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch);
        for (int x = 0; x < glass::SkinWidth; ++x) {
            auto c = character ? themes::characterSkin(x, y, focus, polished, header, *character)
                               : glass::sample(x, y, focus, polished, header);
            if (palette && !character) {
                const auto& target = focus ? palette->accent : palette->metal;
                const float weight = c.b / (focus ? 217.0f : 114.0f);
                const auto channel = [&](Uint8 dark, Uint8 light) {
                    return glass::byte(dark * .2f + light * weight);
                };
                c = {channel(palette->smoke.r, target.r), channel(palette->smoke.g, target.g),
                     channel(palette->smoke.b, target.b), c.a};
            }
            pixels[x] = SDL_MapRGBA(surface->format, c.r, c.g, c.b, c.a);
        }
    }
    auto* skin = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (skin) SDL_SetTextureBlendMode(skin, SDL_BLENDMODE_BLEND);
    return skin;
}

constexpr std::array<int, 54> panelIndices() {
    std::array<int, 54> indices{};
    int i = 0;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            const int a = row * 4 + column;
            for (int v : {a, a + 1, a + 5, a, a + 5, a + 4}) indices[i++] = v;
        }
    }
    return indices;
}

void drawSkin(SDL_Renderer* renderer, SDL_Texture* image, SDL_Rect box, Uint8 alpha, int radius) {
    const float u[]{0, (glass::Feather + radius) / static_cast<float>(glass::SkinWidth),
                     1 - (glass::Feather + radius) / static_cast<float>(glass::SkinWidth), 1};
    const float v[]{0, (glass::Feather + radius) / static_cast<float>(glass::SkinHeight),
                     1 - (glass::Feather + radius) / static_cast<float>(glass::SkinHeight), 1};
    constexpr auto indices = panelIndices();
    const auto axis = [radius](int start, int size) {
        const int cap = std::min(radius, std::max(0, (size - 1) / 2));
        return std::array{start - glass::Feather, start + cap, start + size - cap, start + size + glass::Feather};
    };
    const auto xs = axis(box.x, box.w);
    const auto ys = axis(box.y, box.h);
    std::array<SDL_Vertex, 16> vertices{};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            vertices[row * 4 + col] = {{static_cast<float>(xs[col]), static_cast<float>(ys[row])},
                                       {255, 255, 255, alpha}, {u[col], v[row]}};
    SDL_RenderGeometry(renderer, image, vertices.data(), vertices.size(), indices.data(), indices.size());
}

constexpr int BlurW = 160;
constexpr int BlurH = 90;
constexpr int BlurRadius = 2;

// Each pass runs only when the active source image changes.
void blurPass(const Uint8* input, int inputPitch, Uint8* output, int outputPitch, bool horizontal) {
    for (int y = 0; y < BlurH; ++y)
        for (int x = 0; x < BlurW; ++x)
            for (int channel = 0; channel < 4; ++channel) {
                int sum = 0;
                for (int i = -BlurRadius; i <= BlurRadius; ++i) {
                    const int sx = horizontal ? std::clamp(x + i, 0, BlurW - 1) : x;
                    const int sy = horizontal ? y : std::clamp(y + i, 0, BlurH - 1);
                    sum += input[sy * inputPitch + sx * 4 + channel];
                }
                output[y * outputPitch + x * 4 + channel] = static_cast<Uint8>(sum / (BlurRadius * 2 + 1));
            }
}

} // namespace

SDL_Surface* makeGlassBackdrop(SDL_Surface* source) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
    if (!source) return nullptr;
    Surface small(SDL_CreateRGBSurfaceWithFormat(0, BlurW, BlurH, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    if (!small) return nullptr;
    SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_NONE);
    if (SDL_BlitScaled(source, nullptr, small.get(), nullptr) != 0) return nullptr;
    std::vector<Uint8> intermediate(BlurW * BlurH * 4);
    auto* pixels = static_cast<Uint8*>(small->pixels);
    blurPass(pixels, small->pitch, intermediate.data(), BlurW * 4, true);
    blurPass(intermediate.data(), BlurW * 4, pixels, small->pitch, false);
    return small.release();
}

namespace {
SDL_Texture* loadBackdrop(SDL_Renderer* renderer, const char* path) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
    Surface source(IMG_Load(path), SDL_FreeSurface);
    Surface small(makeGlassBackdrop(source.get()), SDL_FreeSurface);
    if (!small) return nullptr;
    auto* result = SDL_CreateTextureFromSurface(renderer, small.get());
    if (result) SDL_SetTextureBlendMode(result, SDL_BLENDMODE_BLEND);
    return result;
}

void drawRounded(SDL_Renderer* renderer, SDL_Texture* image, SDL_Rect box, int radius,
                    SDL_Color color, const std::array<float, 4>& uv = {0, 0, 1, 1}, float tilt = 0) {
    constexpr int Steps = glass::ArcSteps;
    constexpr int Perimeter = 4 * Steps;
    std::array<SDL_Vertex, Perimeter + 1> vertices{};
    std::array<int, Perimeter * 3> indices{};
    const auto point = [&](float x, float y) {
        const float u = x / box.w, v = y / box.h;
        return SDL_Vertex{{box.x + x + (u - .5f) * (v - .5f) * tilt,
                           box.y + y + (u - .5f) * tilt}, color,
            {std::clamp(std::lerp(uv[0], uv[2], u), 0.0f, 1.0f),
             std::clamp(std::lerp(uv[1], uv[3], v), 0.0f, 1.0f)}};
    };
    vertices[0] = point(box.w / 2.0f, box.h / 2.0f);
    radius = std::clamp(radius, 0, std::min(box.w, box.h) / 2);
    for (int corner = 0; corner < 4; ++corner) {
        const int cx = corner < 2 ? box.w - radius : radius;
        const int cy = (corner == 1 || corner == 2) ? box.h - radius : radius;
        for (int j = 0; j < Steps; ++j) {
            const int i = corner * Steps + j;
            const auto [dx, dy] = glass::cornerOffset(corner, j);
            vertices[i + 1] = point(cx + dx * radius, cy + dy * radius);
            indices[i * 3] = 0;
            indices[i * 3 + 1] = i + 1;
            indices[i * 3 + 2] = (i + 1) % Perimeter + 1;
        }
    }
    SDL_RenderGeometry(renderer, image, vertices.data(), vertices.size(), indices.data(), indices.size());
}

void drawReflection(SDL_Renderer* renderer, SDL_Rect box, float amount, Uint8 opacity, SDL_Color hue) {
    const int width = std::min(108, box.w - 2 * glass::Radius - 8);
    if (width < 12 || amount < 0.1f) return;
    const float x = box.x + glass::Radius + 4 + amount * std::min(17, box.w - width - 2 * glass::Radius - 8);
    const float y = box.y + 1;
    const Uint8 glow = glass::byte(52 * amount * opacity / 255);
    auto clear = hue;
    clear.a = 0;
    hue.a = glow;
    const SDL_Vertex shine[]{
        {{x, y}, clear, {}},
        {{x + width / 2.0f, y}, hue, {}},
        {{x + width, y}, clear, {}},
        {{x + width / 2.0f, y + 5}, clear, {}}
    };
    constexpr int indices[]{0, 1, 3, 1, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, shine, 4, indices, 6);
}
} // namespace

Graphics::Graphics(SDL_Renderer* renderer, const void* font, int fontBytes) : renderer_(renderer) {
    panels_[0] = makePanelSkin(renderer_, false, true);
    panels_[1] = makePanelSkin(renderer_, true, true);
    panels_[2] = makePanelSkin(renderer_, false, false);
    panels_[3] = makePanelSkin(renderer_, false, true, true);
    for (size_t index = 0; index < fonts_.size(); ++index) {
        SDL_RWops* bytes = SDL_RWFromConstMem(font, fontBytes);
        if (bytes) fonts_[index] = TTF_OpenFontRW(bytes, 1, sizes_[index]);
    }
}

Graphics::~Graphics() {
    SDL_DestroyTexture(backdrop_);
    SDL_DestroyTexture(wrappedTexture_);
    for (auto* skin : panels_) SDL_DestroyTexture(skin);
    for (auto* skin : themePanels_) SDL_DestroyTexture(skin);
    clearCharacterTiles();
    for (auto& item : textCache_) SDL_DestroyTexture(item.texture);
    for (auto* font : fonts_) {
        if (font) TTF_CloseFont(font);
    }
    for (auto* font : fallbackFonts_) {
        if (font) TTF_CloseFont(font);
    }
}

bool Graphics::ready() const {
    return panels_[0] && panels_[1] &&
        std::all_of(fonts_.begin(), fonts_.end(), [](auto* font) { return font != nullptr; });
}

void Graphics::setLanguage(localization::Language language) {
    if (language_ == language) return;
    language_ = language;
    const auto glyphs = localization::requiredGlyphs(language);
    needsFallbackFont_ = fonts_[0] && std::any_of(glyphs.begin(), glyphs.end(), [this](char16_t point) {
        return TTF_GlyphIsProvided(fonts_[0], point) == 0;
    });
    for (const auto& item : textCache_) SDL_DestroyTexture(item.texture);
    textCache_.clear();
    SDL_DestroyTexture(wrappedTexture_);
    wrappedTexture_ = nullptr;
    wrappedText_.clear();
}

std::string Graphics::localized(std::string_view text) const {
    return localization::owned(text, language_);
}

TTF_Font* Graphics::uiFont(std::size_t index, Content content) {
    if (content != Content::LanguageName && (!needsFallbackFont_ || content == Content::Verbatim)) return fonts_[index];
    auto& fallback = fallbackFonts_[index];
    if (!fallback) {
        auto* bytes = SDL_RWFromConstMem(localization::fallbackFont, localization::fallbackFontSize);
        if (bytes) fallback = TTF_OpenFontRW(bytes, 1, sizes_[index]);
    }
    return fallback ? fallback : fonts_[index];
}

void Graphics::centered(const std::string& value, SDL_Rect box, int size, SDL_Color color, Content content) {
    const Text* item = renderText(value, size, color, box.w, content);
    if (item) texture(item->texture, {box.x + (box.w - item->width) / 2,
        box.y + (box.h - item->height) / 2, item->width, item->height});
}

void Graphics::roundedImage(SDL_Texture* image, SDL_Rect box, int radius, float tilt) {
    int tw = 0, th = 0;
    if (!image || box.w <= 0 || box.h <= 0 ||
        SDL_QueryTexture(image, nullptr, nullptr, &tw, &th) != 0 || tw <= 0 || th <= 0) return;

    const float imageRatio = static_cast<float>(tw) / th;
    const float boxRatio = static_cast<float>(box.w) / box.h;
    const float insetX = (1 - std::min(1.0f, boxRatio / imageRatio)) / 2;
    const float insetY = (1 - std::min(1.0f, imageRatio / boxRatio)) / 2;
    SDL_BlendMode previous = SDL_BLENDMODE_NONE;
    SDL_GetTextureBlendMode(image, &previous);
    SDL_SetTextureBlendMode(image, SDL_BLENDMODE_BLEND);
    drawRounded(renderer_, image, box, radius, {255, 255, 255, opacity_},
                {insetX, insetY, 1 - insetX, 1 - insetY}, tilt);
    SDL_SetTextureBlendMode(image, previous);
}

void Graphics::roundedRect(SDL_Rect box, SDL_Color color, int radius) {
    if (box.w <= 0 || box.h <= 0) return;
    color.a = color.a * opacity_ / 255;
    drawRounded(renderer_, nullptr, box, radius, color);
}

bool Graphics::setTheme(const themes::Spec& theme) {
    const auto* palette = theme.original() ? nullptr : &theme.palette;
    if (palette == palette_) return true;
    const auto* character = theme.character() ? &theme : nullptr;
    std::array<SDL_Texture*, 4> prepared{};
    if (palette) {
        prepared = {makePanelSkin(renderer_, false, true, false, palette, character),
                    makePanelSkin(renderer_, true, true, false, palette, character),
                    makePanelSkin(renderer_, false, false, false, palette, character),
                    makePanelSkin(renderer_, false, true, true, palette, character)};
        if (std::ranges::any_of(prepared, [](const auto* panel) { return !panel; })) {
            for (auto* panel : prepared) SDL_DestroyTexture(panel);
            return false;
        }
    }
    for (auto* panel : themePanels_) SDL_DestroyTexture(panel);
    themePanels_ = prepared;
    palette_ = palette;
    character_ = character;
    themeBackdrop_ = nullptr;
    return true;
}

void Graphics::useThemeBackdrop(float seconds, SDL_Texture* backdrop, SDL_Rect viewport) {
    focus_.begin(seconds);
    backdropBox_ = viewport;
    themeBackdrop_ = backdrop;
}

void Graphics::setGlassScene(float seconds, std::string_view image, SDL_Rect viewport) {
    themeBackdrop_ = nullptr;
    focus_.begin(seconds);
    backdropBox_ = viewport;
    if (!glassEffects_) image = {};
    if (backdropPath_ != image) {
        backdropPath_ = image;
        SDL_DestroyTexture(backdrop_);
        backdrop_ = image.empty() ? nullptr : loadBackdrop(renderer_, backdropPath_.c_str());
    }
    themeBackdrop_ = backdrop_;
}

void Graphics::begin() {
    ++frame_;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 2, 8, 13, 255);
    SDL_RenderClear(renderer_);
}

void Graphics::end() { SDL_RenderPresent(renderer_); }

void Graphics::setOpacity(float value) {
    opacity_ = static_cast<Uint8>(std::clamp(value, 0.0f, 1.0f) * 255.0f);
}

void Graphics::rect(SDL_Rect box, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a * opacity_ / 255);
    SDL_RenderFillRect(renderer_, &box);
}

void Graphics::line(int x1, int y1, int x2, int y2, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a * opacity_ / 255);
    SDL_RenderDrawLine(renderer_, x1, y1, x2, y2);
}

void Graphics::panel(SDL_Rect box, bool focused, bool selected, bool header) {
    if (box.w <= 0 || box.h <= 0 || !opacity_) return;
    const int radius = character_ ? character_->style.radius : glass::Radius;
    const bool animate = !character_ || characterMotion_;
    const float motion = animate ? focus_.amount({box.x, box.y, box.w, box.h}, focused) : float(focused);
    const float lift = character_ ? character_->style.lift : 1.f;
    const int displacement = animate ? static_cast<int>(std::lround(2 * lift * motion)) : 0;
    const bool menuBar = compactMenuBars_ && character_ && box.h >= 32 && box.h <= 64;
    const bool slimBar = menuBar && character_->id == themes::Id::Noxi3D;
    bool hadClip = false;
    SDL_Rect previousClip{};
    if (slimBar) {
        // Keep the original material and width. Trim only the vertical shadow between rows.
        const SDL_Rect rowClip{box.x - glass::Feather, box.y, box.w + 2 * glass::Feather, box.h};
        auto clip = rowClip;
        hadClip = SDL_RenderIsClipEnabled(renderer_);
        if (hadClip) {
            SDL_RenderGetClipRect(renderer_, &previousClip);
            if (!SDL_IntersectRect(&rowClip, &previousClip, &clip)) return;
        }
        SDL_RenderSetClipRect(renderer_, &clip);
        box.y += 2 - std::min(displacement, 1);
        box.h -= 4;
    } else if (menuBar && (character_->id == themes::Id::Lumi || character_->id == themes::Id::Vyra)) {
        box.y += 1 - displacement;
        box.h -= 2;
    } else box.y -= displacement;

    auto* backdrop = themeBackdrop_;
    if (!header && glassEffects_ && backdrop && box.w >= 320 && box.h >= 130 && backdropBox_.w > 0 && backdropBox_.h > 0) {
        const float x = static_cast<float>(box.x - backdropBox_.x) / backdropBox_.w;
        const float y = static_cast<float>(box.y - backdropBox_.y) / backdropBox_.h;
        drawRounded(renderer_, backdrop, box, radius, {255, 255, 255, glass::byte(opacity_ * 0.24f)},
                    {x, y, x + static_cast<float>(box.w) / backdropBox_.w,
                           y + static_cast<float>(box.h) / backdropBox_.h});
    }

    const auto& panels = palette_ ? themePanels_ : panels_;
    auto* skin = panels[!glassEffects_ && panels[2] ? 2 : 0];
    if (header && panels[3]) skin = panels[3];
    const int glass = character_ ? std::max(82, static_cast<int>(glass_)) : glass_;
    drawSkin(renderer_, skin, box, header ? opacity_ : opacity_ * glass / 100, radius);
    const float selectedGlow = character_ && character_->id == themes::Id::Pyro ? 0.65f : 0.35f;
    const float highlight = selected ? std::max(selectedGlow, motion) : motion;
    if (highlight > 0) {
        drawSkin(renderer_, panels[1], box, glass::byte(opacity_ * highlight * (glassEffects_ ? 1.0f : (character_ ? 0.72f : 0.55f))), radius);
    }
    if (glassEffects_ && animate) drawReflection(renderer_, box, motion, character_ ?
        glass::byte(opacity_ * character_->style.reflection) : opacity_,
        palette_ ? uiColor(palette_->shine) : SDL_Color{149, 234, 255, 255});
    if (slimBar) SDL_RenderSetClipRect(renderer_, hadClip ? &previousClip : nullptr);
}

void Graphics::characterTile(const themes::Spec& theme, SDL_Rect box, bool focused, bool selected) {
    const auto index = static_cast<int>(theme.id) - static_cast<int>(themes::Id::NoxiPixel);
    if (!theme.character() || index < 0 || index >= static_cast<int>(characterTileSkins_.size())) return;
    auto& skins = characterTileSkins_[index];
    if (!skins[0]) skins[0] = makePanelSkin(renderer_, false, true, false, &theme.palette, &theme);
    if (!skins[0]) {
        rect(box, uiColor(theme.palette.smoke));
        return;
    }
    const int radius = theme.style.radius;
    drawSkin(renderer_, skins[0], box, opacity_, radius);
    if (!focused && !selected) return;
    if (!skins[1]) skins[1] = makePanelSkin(renderer_, true, true, false, &theme.palette, &theme);
    if (skins[1]) drawSkin(renderer_, skins[1], box, focused ? opacity_ : opacity_ * 3 / 4, radius);
}

void Graphics::clearCharacterTiles() {
    for (auto& skins : characterTileSkins_) {
        for (auto*& skin : skins) {
            if (skin) SDL_DestroyTexture(std::exchange(skin, nullptr));
        }
    }
}

void Graphics::characterProgress(SDL_Rect box, float fraction) {
    if (!character_ || box.w <= 0 || box.h <= 0) return;
    auto track = uiColor(character_->palette.metal);
    if (character_->id == themes::Id::Pyro) track = uiColor(character_->palette.smoke);
    const auto accent = uiColor(character_->palette.accent);
    const auto shine = uiColor(character_->palette.shine);
    const int width = std::clamp(static_cast<int>(box.w * fraction), 0, box.w);
    const bool pixel = character_->style.material == themes::Material::Pixel;
    const int radius = character_->style.radius / 2;
    if (pixel) {
        rect(box, track);
        if (width > 0) rect({box.x, box.y, width, box.h}, accent);
        for (int x = 8; x < width; x += 8)
            rect({box.x + x, box.y, 1, box.h}, track);
        return;
    }
    roundedRect(box, track, radius);
    if (width <= 0) return;
    roundedRect({box.x, box.y, width, box.h}, accent, radius);
    if (box.h >= 3 && width > 6 && glassEffects_) {
        auto stripe = shine;
        stripe.a = 200;
        line(box.x + 3, box.y + 1, box.x + width - 3, box.y + 1, stripe);
    }
}

void Graphics::panelSweep(SDL_Rect box, polish::Light light, float strength) {
    if (character_ && !characterMotion_) return;
    if (!glassEffects_ || light.opacity <= 0 || box.w < 16 || box.h < 16) return;
    const float inset = std::clamp(box.w * .095f, 5.0f, 14.0f);
    const float side = std::clamp(box.w * .22f, 7.0f, 34.0f);
    const float left = box.x + inset;
    const float right = box.x + box.w - inset;
    const float middle = std::lerp(left - side, right + side, polish::ease(light.phase));
    auto tint = palette_ ? uiColor(palette_->shimmer) : SDL_Color{107, 220, 248, 255};
    const SDL_Color clear{tint.r, tint.g, tint.b, 0};
    const float top = box.y + std::min(7.0f, .18f * box.h);
    const float bottom = box.y + .78f * box.h;
    constexpr int indices[]{0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4};
    SDL_Vertex vertices[6]{};
    for (int i = 0; i < 3; ++i) {
        const float x = std::clamp(middle + (i - 1) * side, left, right);
        const float edge = std::clamp(std::min(x - left, right - x) / std::min(24.0f, side), 0.0f, 1.0f);
        tint.a = glass::byte((i == 1 ? 78 : 0) * edge * light.opacity * strength * opacity_ / 255);
        vertices[i * 2] = {{x, top}, tint, {}};
        vertices[i * 2 + 1] = {{std::max(left, x - .38f * side), bottom}, clear, {}};
    }
    SDL_RenderGeometry(renderer_, nullptr, vertices, 6, indices, 12);
}

void Graphics::edgePulse(SDL_Rect box, polish::Light light, float strength) {
    if (character_ && !characterMotion_) return;
    if (light.opacity <= 0) return;
    const float x = box.x + box.w / 2.0f;
    const float y = box.y + 1.5f;
    const float radius = std::lerp(36.0f, box.w / 2.0f - glass::Radius, polish::ease(light.phase));
    auto glow = palette_ ? uiColor(palette_->shimmer) : SDL_Color{94, 224, 245, 255};
    glow.a = glass::byte(96 * light.opacity * strength * opacity_ / 255);
    const SDL_Color clear{glow.r, glow.g, glow.b, 0};
    const SDL_Vertex edge[]{
        {{x - radius, y}, clear, {}}, {{x, y}, glow, {}}, {{x + radius, y}, clear, {}},
        {{x, y - 2}, clear, {}}, {{x, y + 7}, clear, {}}
    };
    constexpr int indices[]{0, 3, 1, 1, 3, 2, 0, 1, 4, 1, 2, 4};
    SDL_RenderGeometry(renderer_, nullptr, edge, 5, indices, 12);
}

void Graphics::marquee(const std::string& value, SDL_Rect box, int size, SDL_Color color, float seconds) {
    if (seconds < 0.65f) {
        centered(value, box, size, color, Content::Verbatim);
        return;
    }
    const auto* item = renderText(value, size, color, std::numeric_limits<int>::max(), Content::Verbatim);
    if (!item) {
        wrappedLabel(value, box, size, color, Content::Verbatim);
        return;
    }
    const int width = std::min(box.w, item->width);
    const int offset = polish::marqueeOffset(item->width - width, seconds - 0.65f);
    const SDL_Rect clip{offset, 0, width, item->height};
    texture(item->texture, {box.x + (box.w - width) / 2, box.y + (box.h - item->height) / 2,
                           width, item->height}, &clip);
}

void Graphics::wrappedLabel(const std::string& value, SDL_Rect box, int size, SDL_Color color, Content content) {
    const auto* item = renderText(value, size, color, box.w, content, true);
    if (!item) return;
    const float scale = std::min({1.0f, box.w / static_cast<float>(item->width),
                                box.h / static_cast<float>(item->height)});
    texture(item->texture, {box.x, box.y, static_cast<int>(scale * item->width),
                           static_cast<int>(scale * item->height)});
}

Graphics::Text* Graphics::renderText(const std::string& original, int size, SDL_Color color, int maxWidth,
                                    Content content, bool wrapped) {
    std::string scratch;
    const auto value = content == Content::Interface ? localization::translate(original, language_, scratch)
                                                     : std::string_view(original);
    if (value.empty()) return nullptr;
    for (auto& item : textCache_) {
        if (item.value == value && item.size == size && item.maxWidth == maxWidth && item.wrapped == wrapped && item.content == content && item.color.r == color.r &&
            item.color.g == color.g && item.color.b == color.b) {
            item.frame = frame_;
            return &item;
        }
    }

    const auto sizeIndex = std::find(sizes_.begin(), sizes_.end(), size) - sizes_.begin();
    if (sizeIndex >= static_cast<ptrdiff_t>(fonts_.size()) || !fonts_[sizeIndex]) return nullptr;
    auto* font = uiFont(static_cast<std::size_t>(sizeIndex), content);
    std::string shortened(value);
    int width = 0;
    if (TTF_SizeUTF8(font, shortened.c_str(), &width, nullptr) < 0) return nullptr;
    if (!wrapped && width > maxWidth) {
        size_t end = shortened.size();
        do {
            // Replace complete UTF-8 code points until the ellipsis fits.
            --end;
            while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xc0) == 0x80) --end;
            shortened = std::string(value.substr(0, end)) + "…";
            if (TTF_SizeUTF8(font, shortened.c_str(), &width, nullptr) < 0) return nullptr;
        } while (width > maxWidth && end > 0);
    }
    if (!wrapped && width > maxWidth) return nullptr;
    SDL_Surface* surface = wrapped ? TTF_RenderUTF8_Blended_Wrapped(font, shortened.c_str(), color, maxWidth)
                                   : TTF_RenderUTF8_Blended(font, shortened.c_str(), color);
    if (!surface) return nullptr;
    Text item{std::string(value), size, maxWidth, color, SDL_CreateTextureFromSurface(renderer_, surface),
              surface->w, surface->h, frame_, wrapped, content};
    SDL_FreeSurface(surface);
    if (!item.texture) return nullptr;

    constexpr size_t TextCacheLimit = 96;
    if (textCache_.size() == TextCacheLimit) {
        auto oldest = std::min_element(textCache_.begin(), textCache_.end(),
                                       [](const Text& a, const Text& b) { return a.frame < b.frame; });
        SDL_DestroyTexture(oldest->texture);
        *oldest = std::move(item);
        return &*oldest;
    }
    textCache_.push_back(std::move(item));
    return &textCache_.back();
}

void Graphics::wrappedTitle(const std::string& original, SDL_Rect box, Content content) {
    const auto value = content == Content::Interface ? localized(original) : original;
    if (value != wrappedText_ || content != wrappedContent_ || box.w != wrappedLimit_ || box.h != wrappedHeightLimit_) {
        SDL_DestroyTexture(wrappedTexture_);
        wrappedTexture_ = nullptr;
        wrappedText_ = value;
        wrappedContent_ = content;
        wrappedLimit_ = box.w;
        wrappedHeightLimit_ = box.h;
        std::string text = value;
        for (char& character : text)
            if (character == '\n' || character == '\r' || character == '\t') character = ' ';
        SDL_Surface* surface = nullptr;
        for (int sizeIndex = 4; sizeIndex >= 0; --sizeIndex) {
            SDL_FreeSurface(surface);
            surface = TTF_RenderUTF8_Blended_Wrapped(uiFont(static_cast<std::size_t>(sizeIndex), content), text.c_str(), White, box.w);
            if (surface && surface->w <= box.w && surface->h <= box.h) break;
        }
        if (surface) {
            wrappedWidth_ = surface->w;
            wrappedHeight_ = surface->h;
            wrappedTexture_ = SDL_CreateTextureFromSurface(renderer_, surface);
            SDL_FreeSurface(surface);
        }
    }
    if (!wrappedTexture_) return;
    const float scale = std::min({1.0f, static_cast<float>(box.w) / wrappedWidth_,
                                 static_cast<float>(box.h) / wrappedHeight_});
    texture(wrappedTexture_, {box.x, box.y, static_cast<int>(scale * wrappedWidth_),
                              static_cast<int>(scale * wrappedHeight_)});
}

void Graphics::label(const std::string& value, int x, int y, int size, SDL_Color color, int maxWidth,
                     Content content) {
    const Text* item = renderText(value, size, color, maxWidth, content);
    if (item) texture(item->texture, {x, y, item->width, item->height});
}

void Graphics::texture(SDL_Texture* image, SDL_Rect dest, const SDL_Rect* source) {
    if (!image) return;
    if (opacity_ != 255) SDL_SetTextureAlphaMod(image, opacity_);
    SDL_RenderCopy(renderer_, image, source, &dest);
    if (opacity_ != 255) SDL_SetTextureAlphaMod(image, 255);
}

void Graphics::cover(SDL_Texture* image, SDL_Rect dest) {
    if (!image) {
        rect(dest, {7, 26, 40, 255});
        const int cy = dest.y + dest.h / 2;
        const int cx = dest.x + dest.w / 2;
        line(cx - 20, cy, cx, cy - 20, Cyan);
        line(cx, cy - 20, cx + 20, cy, Cyan);
        line(cx + 20, cy, cx, cy + 20, Cyan);
        line(cx, cy + 20, cx - 20, cy, Cyan);
        return;
    }
    int width = 0;
    int height = 0;
    if (SDL_QueryTexture(image, nullptr, nullptr, &width, &height) != 0 || width <= 0 || height <= 0) return;
    // Preserve the full square Switch icon.
    const double scale = std::min(static_cast<double>(dest.w) / width, static_cast<double>(dest.h) / height);
    const int drawWidth = static_cast<int>(width * scale);
    const int drawHeight = static_cast<int>(height * scale);
    texture(image, {dest.x + (dest.w - drawWidth) / 2, dest.y + (dest.h - drawHeight) / 2,
                    drawWidth, drawHeight});
}
