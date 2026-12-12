    float gridScroll_ = 0, gridTouchY_ = 0, gridTouchOrigin_ = 0, gridFocusAmount_ = 0;
    int gridTouchX_ = 0, gridFirst_ = 0, gridFocusedItem_ = -1;
    bool gridDragging_ = false, gridTouchOwned_ = false;

    bool gridHome() const { return page_ == Page::Home && preferences_.libraryView.enabled; }

    void resetGridScroll() {
        const auto count = library_ ? library_->count() : 0;
        gridFirst_ = count ? glass_grid::follow(0, std::clamp(selected_, 0, count - 1), count,
                                               preferences_.libraryView.columns) : 0;
        gridScroll_ = static_cast<float>(gridFirst_);
        gridDragging_ = gridTouchOwned_ = false;
    }

    void flipLibraryView() {
        preferences_.libraryView.enabled = !preferences_.libraryView.enabled;
        resetGridScroll();
        touchOwner_.reset();
        coverTouchActive_ = coverTouchOwned_ = false;
        navigation_.blockHeld();
        coverHits_ = {};
        controlCount_ = 0;
        savePreferences();
    }

    static SDL_Rect gridViewport() {
        return {glass_grid::Left, glass_grid::Top, glass_grid::Width, glass_grid::Height};
    }

    void gridCover(SDL_Texture* texture, SDL_Rect box, int radius, float tilt) {
        int width = 0, height = 0;
        if (!texture || SDL_QueryTexture(texture, nullptr, nullptr, &width, &height) != 0 ||
            width < 1 || height < 1) return;
        const float scale = std::min(static_cast<float>(box.w) / width, static_cast<float>(box.h) / height);
        const int dw = std::max(1, static_cast<int>(width * scale));
        const int dh = std::max(1, static_cast<int>(height * scale));
        ui_.roundedImage(texture, {box.x + (box.w - dw) / 2, box.y + (box.h - dh) / 2, dw, dh}, radius, tilt);
    }

    void gridTick(float duration) {
        const int count = library_->count();
        if (!count) return;
        const int columns = preferences_.libraryView.columns;
        selected_ = std::clamp(selected_, 0, count - 1);
        if (gridTouchOwned_ && !touchOwner_) gridDragging_ = gridTouchOwned_ = false;
        if (!gridDragging_) {
            gridFirst_ = glass_grid::follow(gridFirst_, selected_, count, columns);
            const float blend = preferences_.motion ? std::min(1.0f, duration * 14.0f) : 1.0f;
            gridScroll_ += (gridFirst_ - gridScroll_) * blend;
            if (std::abs(gridFirst_ - gridScroll_) < .015f) gridScroll_ = static_cast<float>(gridFirst_);
        }
        if (gridFocusedItem_ != selected_) {
            gridFocusedItem_ = selected_;
            gridFocusAmount_ = 0;
        }
        gridFocusAmount_ = preferences_.motion ? std::min(1.0f, gridFocusAmount_ + duration * 6.0f) : 1.0f;
        const int from = static_cast<int>(gridScroll_) * columns;
        const int until = std::min(count, from + (glass_grid::Rows + 1) * columns);
        std::array<int, CoverCacheSize> wanted{};
        std::size_t length = 0;
        const auto request = [&](int index) {
            if (index >= count || length == wanted.size() ||
                std::find(wanted.begin(), wanted.begin() + length, index) != wanted.begin() + length) return;
            wanted[length++] = index;
        };
        const int row = gridDragging_ ? static_cast<int>(std::round(gridScroll_)) : gridFirst_;
        if (!gridDragging_) request(selected_);
        for (int i = 0; i < glass_grid::Rows * columns; ++i) request(row * columns + i);
        for (int i = from; i < until && length < wanted.size(); ++i) request(i);
        library_->updateVisible(std::span<const int>(wanted.data(), length));
    }

    void drawGrid() {
        const int count = library_->count(), columns = preferences_.libraryView.columns;
        const auto viewport = gridViewport();
        const int offset = static_cast<int>(gridScroll_ * glass_grid::Pitch + 0.5f);
        const int first = std::max(0, offset / glass_grid::Pitch) * columns;
        const int last = std::min(count, first + (glass_grid::Rows + 1) * columns);
        const bool hadClip = SDL_RenderIsClipEnabled(renderer_) == SDL_TRUE;
        SDL_Rect saved{};
        SDL_RenderGetClipRect(renderer_, &saved);
        SDL_Rect clip = viewport;
        if (hadClip && !SDL_IntersectRect(&viewport, &saved, &clip)) return;
        SDL_RenderSetClipRect(renderer_, &clip);
        const auto& theme = themes_.active();
        const int radius = theme.character() ? theme.style.radius : glass::Radius;
        const int coverRadius = theme.character() ? radius / 2 : 8;
        auto shadow = uiColor(theme.palette.smoke);
        shadow.a = glass::byte(90.0f * preferences_.shadows / 100);
        for (int index = first; index < last; ++index) {
            const auto card = glass_grid::tile(index, columns, offset);
            const SDL_Rect box{card.x, card.y, card.w, card.h};
            SDL_Rect hit{};
            if (!SDL_IntersectRect(&box, &clip, &hit)) continue;
            const bool focused = coverFocused() && index == selected_;
            const bool selected = index == selected_;
            const int grow = selected ? static_cast<int>(4 * gridFocusAmount_) : 0;
            if (shadow.a) ui_.roundedRect({box.x + 1, box.y + 4, box.w + 2, box.h + 1}, shadow, radius);
            ui_.panel(box, focused, selected);
            const auto* game = library_->cached(index);
            if (game && game->cover) {
                const SDL_Rect art{box.x + 10 - grow, box.y + 8 - grow, box.w - 20 + 2 * grow, box.h - 37 + 2 * grow};
                const float tilt = focused ? glass_grid::coverTilt(gridFocusAmount_) : 0;
                gridCover(game->cover, art, coverRadius, tilt);
                if (preferences_.reflections) {
                    auto highlight = uiColor(theme.palette.shine);
                    highlight.a = focused ? 114 : 48;
                    ui_.line(box.x + 20, box.y + 5, box.x + box.w / 2, box.y + 5, highlight);
                    if (focused && preferences_.coverSweep)
                        ui_.panelSweep(art, selectionLights_.sweep, polish::intensity(preferences_.effectLevel));
                }
            }
            if (focused && preferences_.shortcutPulse)
                ui_.edgePulse(box, selectionLights_.pulse, polish::intensity(preferences_.effectLevel));
            ui_.centered(game ? game->name : "Wird geladen …",
                         {box.x + 8, box.y + box.h - 26, box.w - 16, 24}, 16,
                         focused ? Cyan : White, game ? Graphics::Content::Verbatim : Graphics::Content::Interface);
            add(hit, Action::GridGame, 1, index, index);
        }
        SDL_RenderSetClipRect(renderer_, hadClip ? &saved : nullptr);
    }

    bool gridFinger(const SDL_TouchFingerEvent& event, int x, int y) {
        const auto owner = std::pair{event.touchId, event.fingerId};
        if (!gridHome() || overlay_ != Overlay::None || !library_->count() ||
                pendingGameHandoff_ || removalBusy_ || gameDataBusy_) {
            if (gridTouchOwned_ && touchOwner_ == owner) {
                gridTouchOwned_ = gridDragging_ = false;
                touchOwner_.reset();
                return event.type != SDL_FINGERDOWN;
            }
            return false;
        }
        const SDL_Point point{x, y};
        const auto clip = gridViewport();
        if (event.type == SDL_FINGERDOWN) {
            if (touchOwner_ || !SDL_PointInRect(&point, &clip)) return false;
            touchOwner_ = owner;
            gridTouchOwned_ = true;
            gridTouchX_ = x;
            gridTouchY_ = static_cast<float>(y);
            gridTouchOrigin_ = gridScroll_;
            gridDragging_ = false;
            return true;
        }
        if (!gridTouchOwned_ || touchOwner_ != owner) return false;
        const int columns = preferences_.libraryView.columns;
        const int count = library_->count();
        if (event.type == SDL_FINGERMOTION) {
            if (std::abs(y - gridTouchY_) > 16 || std::abs(x - gridTouchX_) > 16) gridDragging_ = true;
            if (gridDragging_)
                gridScroll_ = std::clamp(gridTouchOrigin_ + (gridTouchY_ - y) / glass_grid::Pitch, 0.0f,
                    static_cast<float>(std::max(0, glass_grid::lastRow(count, columns) - glass_grid::Rows + 1)));
            return true;
        }
        touchOwner_.reset();
        gridTouchOwned_ = false;
        if (std::exchange(gridDragging_, false)) {
            gridFirst_ = static_cast<int>(std::round(gridScroll_));
            const int start = gridFirst_ * columns;
            const int end = std::min(count, start + glass_grid::Rows * columns);
            if (selected_ < start || selected_ >= end)
                selectTouchedCover(std::clamp(selected_, start, end - 1));
        } else if (SDL_PointInRect(&point, &clip)) {
            touch(event.x, event.y);
        }
        return true;
    }
