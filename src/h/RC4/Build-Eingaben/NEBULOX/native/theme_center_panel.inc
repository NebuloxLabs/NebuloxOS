    bool originalThemeCategory_ = false;
    bool characterTilesOpen_ = false;
    bool themeCenterInDesign() const { return page_ == Page::Design && settingsPane_ == 0; }

    void updateThemeCenter() {
        if (themeCenterInDesign() && !originalThemeCategory_) {
            themes_.prepareCharacterPreviews();
            characterTilesOpen_ = true;
        } else {
            if (characterTilesOpen_) {
                themes_.releaseCharacterPreviews();
                ui_.clearCharacterTiles();
                characterTilesOpen_ = false;
            }
            if (themeCenterInDesign()) themes_.preparePreviews();
        }
    }

    void flipThemeCategory() {
        if (!themeCenterInDesign() || overlay_ != Overlay::None || previewTheme_) return;
        originalThemeCategory_ = !originalThemeCategory_;
        row_ = 0;
        column_ = 3;
        controlCount_ = 0;
    }

    void themeGallery(int x) {
        auto* atlas = originalThemeCategory_ ? themes_.previews() : themes_.characterPreviews();
        const auto& active = themes_.active();
        if (previewTheme_) {
            const auto& preview = themes::get(*previewTheme_);
            const SDL_Rect screen{x + 10, 149, 782, 431};
            ui_.panel(screen);
            auto* previewArt = preview.id == themes::Id::Pyro ? themes_.pyroPreview() : atlas;
            themes::drawPreview(renderer_, previewArt, preview, {screen.x + 65, screen.y + 12, 652, 367});
            ui_.label(preview.name, screen.x + 22, 544, 22, White, 438, Graphics::Content::Verbatim);
            if (preview.character()) {
                for (std::size_t i = 0; i < preview.style.swatches.size(); ++i)
                    ui_.roundedRect({screen.x + 510 + static_cast<int>(i) * 62, 544, 53, 23},
                                    uiColor(preview.style.swatches[i]), 5);
            }
            refButton({x + 10, 592, 178, 45}, "Abbrechen", Action::CancelTheme, 10, 1);
            if (themes_.readyToSelect() && (preview.id != themes::Id::Pyro || themes_.pyroPreview())) {
                refButton({x + 204, 592, 250, 45}, "Design übernehmen", Action::ActivateTheme, 10, 2);
                refButton({x + 469, 592, 322, 45}, "Standarddesign wiederherstellen", Action::ThemeReset, 10, 3);
            } else ui_.label(themes_.readyToSelect() ? "PYRØ-Bildressourcen fehlen oder sind beschädigt." : "Theme wird geladen …",
                             x + 215, 605, 18, Muted, 510);
            return;
        }

        ui_.label("Theme Center", x, 146, 18, White, 158);
        refButton(rect(themes::center::category(x)), originalThemeCategory_ ? "Character Edition" : "NEBULØX Original Design",
                  Action::ThemeCategory, 0, 3);
        const auto summary = themes::center::active(x);
        const auto activeText = ui_.localized("Aktiv") + " · " + (active.character() ? active.style.shortName : active.name);
        ui_.label(activeText, summary.x, summary.y, 16, White, summary.w, Graphics::Content::Verbatim);

        for (std::size_t i = 0; i < themes::center::count(originalThemeCategory_); ++i) {
            const auto& item = themes::get(themes::center::theme(originalThemeCategory_, i));
            if (item.id == themes::Id::Pyro && !themes_.pyroPreview()) continue;
            const int column = static_cast<int>(i) + 1;
            const auto tile = themes::center::tile(x, static_cast<int>(i), originalThemeCategory_);
            const auto box = rect(tile);
            const auto image = rect(themes::center::image(tile, originalThemeCategory_));
            const bool selected = active.id == item.id;
            if (item.character()) {
                ui_.characterTile(item, box, focus(1, column), selected);
                if (item.id == themes::Id::Pyro) {
                    if (auto* pyro = themes_.pyroPreview()) ui_.texture(pyro, image, nullptr);
                    else ui_.rect(image, uiColor(item.palette.smoke));
                } else if (atlas) {
                    const auto src = themes::characterThumbnail(static_cast<int>(item.id) - static_cast<int>(themes::Id::NoxiPixel));
                    const SDL_Rect clip = rect(src);
                    ui_.texture(atlas, image, &clip);
                } else ui_.rect(image, uiColor(item.palette.smoke));
            } else {
                ui_.panel(box, focus(1, column), selected);
                themes::drawPreview(renderer_, atlas, item, image);
            }
            const auto text = item.character() ? uiColor(item.palette.text) : White;
            ui_.centered(item.character() ? item.style.shortName : item.name,
                         {box.x + 7, box.y + 82, box.w - 14, 26}, 18, text, Graphics::Content::Verbatim);

            add(box, Action::Theme, 1, column, static_cast<int>(item.id));
        }
    }

    void dismissThemePreview() {
        if (!previewTheme_) return;
        row_ = 1;
        column_ = themes::center::column(originalThemeCategory_, *previewTheme_);
        previewTheme_.reset();
        controlCount_ = 0;
    }

    void activateTheme(bool reset = false) {
        if (!previewTheme_ || !themeCenterInDesign() || overlay_ != Overlay::None) return;
        const auto target = reset ? themes::Id::Blue : *previewTheme_;
        if (themes_.active().id == target || themes_.select(target)) dismissThemePreview();
    }
