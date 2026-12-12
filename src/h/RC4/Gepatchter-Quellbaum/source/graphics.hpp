#pragma once

#include "glass_style.hpp"
#include "polish_motion.hpp"
#include "theme_model.hpp"
#include "localization.hpp"

#include <SDL.h>
#include <SDL_ttf.h>
#include <array>
#include <string>
#include <string_view>
#include <vector>

inline constexpr int Width = 1280;
inline constexpr int Height = 720;
constexpr SDL_Color uiColor(glass::Color c) { return {c.r, c.g, c.b, c.a}; }
inline SDL_Color Cyan = uiColor(glass::Accent);
inline SDL_Color White = uiColor(glass::Text);
inline SDL_Color Muted = uiColor(glass::Muted);
inline SDL_Color InactiveIcon = uiColor(glass::InactiveIcon);

// Software-only blur preparation is also used by the theme loader worker.
SDL_Surface* makeGlassBackdrop(SDL_Surface* source);

class Graphics {
public:
    Graphics(SDL_Renderer* renderer, const void* font, int fontBytes);
    ~Graphics();

    Graphics(const Graphics&) = delete;
    Graphics& operator=(const Graphics&) = delete;

    bool ready() const;
    void begin();
    void end();
    void setOpacity(float value);
    void setLanguage(localization::Language language);
    std::string localized(std::string_view text) const;
    using Content = localization::Content;
    bool setTheme(const themes::Spec& theme);
    void setCompactMenuBars(bool enabled) { compactMenuBars_ = enabled; }
    void setCharacterMotion(bool enabled) { characterMotion_ = enabled; }
    void characterProgress(SDL_Rect box, float fraction);
    void useThemeBackdrop(float seconds, SDL_Texture* backdrop, SDL_Rect viewport);
    void setGlassScene(float seconds, std::string_view image, SDL_Rect viewport);
    void setGlass(int value, bool effects) { glass_ = value; glassEffects_ = effects; }
    void rect(SDL_Rect box, SDL_Color color);
    void roundedRect(SDL_Rect box, SDL_Color color, int radius = glass::Radius);
    void line(int x1, int y1, int x2, int y2, SDL_Color color);
    void characterTile(const themes::Spec& theme, SDL_Rect box, bool focused, bool selected);
    void clearCharacterTiles();
    void panel(SDL_Rect box, bool focused = false, bool selected = false, bool header = false);
    void panelSweep(SDL_Rect box, polish::Light light, float strength);
    void edgePulse(SDL_Rect box, polish::Light light, float strength);
    void marquee(const std::string& text, SDL_Rect box, int size, SDL_Color color, float seconds);
    void wrappedLabel(const std::string& text, SDL_Rect box, int size, SDL_Color color,
                      Content content = Content::Interface);
    void wrappedTitle(const std::string& text, SDL_Rect box, Content content = Content::Verbatim);
    void centered(const std::string& text, SDL_Rect box, int size, SDL_Color color,
                  Content content = Content::Interface);
    void roundedImage(SDL_Texture* image, SDL_Rect box, int radius, float tilt = 0);
    void label(const std::string& text, int x, int y, int size, SDL_Color color, int maxWidth,
               Content content = Content::Interface);
    void texture(SDL_Texture* image, SDL_Rect dest, const SDL_Rect* source = nullptr);
    void cover(SDL_Texture* image, SDL_Rect dest);

private:
    struct Text {
        std::string value;
        int size;
        int maxWidth;
        SDL_Color color;
        SDL_Texture* texture;
        int width;
        int height;
        unsigned frame;
        bool wrapped;
        Content content;
    };

    SDL_Renderer* renderer_;
    Uint8 opacity_ = 255;
    int glass_ = 100;
    bool glassEffects_ = true;
    std::array<int, 6> sizes_{16, 18, 22, 26, 34, 46};
    std::array<TTF_Font*, 6> fonts_{};
    std::array<TTF_Font*, 6> fallbackFonts_{};
    localization::Language language_ = localization::Language::German;
    bool needsFallbackFont_ = false;
    std::array<SDL_Texture*, 4> panels_{};
    std::array<SDL_Texture*, 4> themePanels_{};
    std::array<std::array<SDL_Texture*, 2>, themes::CharacterCatalog.size()> characterTileSkins_{};
    const themes::Palette* palette_ = nullptr;
    const themes::Spec* character_ = nullptr;
    bool characterMotion_ = true;
    bool compactMenuBars_ = false;
    SDL_Texture* themeBackdrop_ = nullptr;
    glass::FocusMotion focus_;
    SDL_Texture* backdrop_ = nullptr;
    std::string backdropPath_;
    SDL_Rect backdropBox_{};
    std::vector<Text> textCache_;
    unsigned frame_ = 0;
    std::string wrappedText_;
    SDL_Texture* wrappedTexture_ = nullptr;
    Content wrappedContent_ = Content::Verbatim;
    int wrappedLimit_ = 0;
    int wrappedHeightLimit_ = 0;
    int wrappedWidth_ = 0;
    int wrappedHeight_ = 0;

    TTF_Font* uiFont(std::size_t index, Content content);
    Text* renderText(const std::string& value, int size, SDL_Color color, int maxWidth, Content content,
                     bool wrapped = false);
};
