    int tvSizeOriginal_ = tv_size::Default, tvSizePreview_ = tv_size::Default;
    static constexpr SDL_Rect TvSizeSlider{334, 537, 612, 44};

    enum class TvSizeAction { Smaller, Larger, Reset, Save };

    void tvSizeFeedback(tv_size::Outcome outcome) {
        using tv_size::Status;
        switch (outcome.status) {
            case Status::Ok: notice("TV-Wert gespeichert. Wirkung am Fernseher bitte prüfen."); break;
            case Status::NotDocked: notice("Nur im TV-Modus verfügbar."); break;
            case Status::Changed: notice("TV-Einstellung wurde geändert. Öffne die Vorschau erneut."); break;
            case Status::UnsupportedValue: notice("Die TV-Bildgröße liegt außerhalb des unterstützten Bereichs."); break;
            case Status::ServiceError: showActionFailure("TV-Bildgröße", outcome.result); break;
            case Status::Unconfirmed: notice("Speichern der TV-Bildgröße konnte nicht bestätigt werden."); break;
        }
    }

    void logTvSize(const char* phase, const tv_size::Outcome& outcome, int expected = -1, int target = -1) {
        native_home::logLifecycle(phase,
            "mode=%u stage=%s status=%u rc=0x%08X expected_percent=%d target_percent=%d before_underscan=%lld readback_underscan=%lld",
            static_cast<unsigned>(appletGetOperationMode()), outcome.stage, static_cast<unsigned>(outcome.status), outcome.result,
            expected, target, outcome.before ? static_cast<long long>(*outcome.before) : -1ll,
            outcome.readback ? static_cast<long long>(*outcome.readback) : -1ll);
    }

    void openTvSize() {
        if (overlay_ != Overlay::None || page_ != Page::Design || settingsPane_ != 0 || previewTheme_) return;
        const auto current = tv_size::read();
        logTvSize("tv-size-open", current);
        if (current.status != tv_size::Status::Ok) {
            tvSizeFeedback(current);
            return;
        }
        tvSizeOriginal_ = tvSizePreview_ = current.percent;
        showGlassDialog(Overlay::TvSize);
    }

    void adjustTvSize(int direction) {
        tvSizePreview_ = std::clamp(tvSizePreview_ + direction, tv_size::Minimum, tv_size::Default);
    }

    void tvSizeCommand(TvSizeAction command) {
        if (overlay_ != Overlay::TvSize) return;
        switch (command) {
            case TvSizeAction::Smaller: adjustTvSize(-1); break;
            case TvSizeAction::Larger: adjustTvSize(1); break;
            case TvSizeAction::Reset: tvSizePreview_ = tv_size::Default; break;
            case TvSizeAction::Save: {
                const auto outcome = tv_size::save(tvSizeOriginal_, tvSizePreview_);
                logTvSize("tv-size-save", outcome, tvSizeOriginal_, tvSizePreview_);
                closeOverlay();
                tvSizeFeedback(outcome);
                break;
            }
        }
    }

    bool touchTvSizeSlider(SDL_Point point) {
        if (overlay_ != Overlay::TvSize || !SDL_PointInRect(&point, &TvSizeSlider)) return false;
        constexpr int range = tv_size::Default - tv_size::Minimum;
        const int offset = point.x - TvSizeSlider.x;
        tvSizePreview_ = tv_size::Minimum + (range * offset + TvSizeSlider.w / 2) / TvSizeSlider.w;
        row_ = 0;
        column_ = 0;
        return true;
    }

    void tvSizeDialog() {
        if (appletGetOperationMode() != AppletOperationMode_Console) {
            native_home::logLifecycle("tv-size-undock", "draft_percent=%d", tvSizePreview_);
            closeOverlay();
            notice("Nur im TV-Modus verfügbar.");
            return;
        }
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 210});
        ui_.panel({102, 55, 1076, 609});
        ui_.label("Bildschirmgröße anpassen", 136, 81, 32, White, 1010);
        ui_.line(136, 127, 1144, 127, paletteDivider());

        constexpr SDL_Rect frame{304, 151, 672, 378};
        ui_.panel(frame);
        const int borderX = tv_size::inset(frame.w, tvSizePreview_);
        const int borderY = tv_size::inset(frame.h, tvSizePreview_);
        const SDL_Rect bounds{frame.x + borderX, frame.y + borderY, frame.w - borderX * 2, frame.h - borderY * 2};
        const int farX = bounds.x + bounds.w - 3, farY = bounds.y + bounds.h - 3;
        for (const int left : {bounds.x, farX - 25}) {
            ui_.rect({left, bounds.y, 28, 3}, Cyan);
            ui_.rect({left, farY, 28, 3}, Cyan);
        }
        for (const int left : {bounds.x, farX}) {
            ui_.rect({left, bounds.y, 3, 28}, Cyan);
            ui_.rect({left, farY - 25, 3, 28}, Cyan);
        }
        ui_.centered("Schematische Vorschau", {frame.x + 30, 244, frame.w - 60, 42}, 21, Muted);
        ui_.centered(std::to_string(tvSizePreview_) + " %", {frame.x + 30, 290, frame.w - 60, 91}, 54, White);

        ui_.centered("Änderung der TV-Ausgabe nicht überprüfbar.", {frame.x + 30, 444, frame.w - 60, 35}, 18, Muted);

        const float fraction = (tvSizePreview_ - tv_size::Minimum) / float(tv_size::Default - tv_size::Minimum);
        track({TvSizeSlider.x, 557, TvSizeSlider.w, 5}, fraction);
        ui_.roundedRect({TvSizeSlider.x + static_cast<int>(TvSizeSlider.w * fraction) - 5, 550, 10, 19}, Cyan);

        const auto command = [&](SDL_Rect box, const char* text, int row, int column, TvSizeAction action) {
            refButton(box, text, Action::TvSizeCommand, row, column, -1, static_cast<int>(action));
        };
        command({148, 537, 155, 44}, "−", 0, 0, TvSizeAction::Smaller);
        command({977, 537, 155, 44}, "+", 0, 1, TvSizeAction::Larger);
        refButton({148, 602, 220, 42}, "Abbrechen", Action::Cancel, 1, 0);
        command({508, 602, 264, 42}, "Standard (100 %)", 1, 1, TvSizeAction::Reset);
        command({882, 602, 250, 42}, "TV-Wert speichern", 1, 2, TvSizeAction::Save);
    }
