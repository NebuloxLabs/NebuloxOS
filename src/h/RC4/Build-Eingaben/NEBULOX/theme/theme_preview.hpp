#pragma once

#include "theme_model.hpp"
#include <SDL.h>

namespace themes {
void drawPreview(SDL_Renderer* renderer, SDL_Texture* atlas, const Spec& theme, SDL_Rect box);
void drawCharacterLight(SDL_Renderer* renderer, const Spec& theme, float time);
void drawAuroraLight(SDL_Renderer* renderer, float time);
} // namespace themes
