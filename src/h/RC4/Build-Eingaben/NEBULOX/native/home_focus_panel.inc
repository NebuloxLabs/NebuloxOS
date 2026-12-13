    std::array<std::optional<Control>, 16> settingsFocus_{}, systemFocus_{};

    struct RenderedFocus { Page page; Overlay overlay; int pane; Control control; };
    std::optional<RenderedFocus> renderedFocus_, explicitFocus_;

    struct PendingListFocus { Page page; Overlay overlay; Action entry; int direction, column; };
    std::optional<PendingListFocus> pendingListFocus_;

    bool splitNavigation() const {
        return overlay_ == Overlay::None &&
               (page_ == Page::System || (page_ == Page::Design && !previewTheme_));
    }

    bool sidebarControl(const Control& item) const {
        return item.column == 0 && (item.action == Action::Pane || item.action == Action::ExpansionTool);
    }

    std::optional<Control>& contentFocus() {
        return page_ == Page::Design ? settingsFocus_.at(settingsPane_) : systemFocus_.at(systemPane_);
    }

    void focusControl(const Control& item) {
        row_ = item.row;
        column_ = item.column;
        explicitFocus_ = RenderedFocus{page_, overlay_, splitNavigation() ? activeSidebarRow() : 0, item};
    }

    bool restoreContentFocus() {
        const auto& wanted = contentFocus();
        if (!wanted) return false;
        for (std::size_t i = 0; i < controlCount_; ++i) {
            const auto& item = controls_[i];
            if (item.row == wanted->row && item.column == wanted->column &&
                item.action == wanted->action && item.parameter == wanted->parameter) {
                focusControl(item);
                return true;
            }
        }
        return false;
    }

    const Control* focusedControl() const {
        const int pane = splitNavigation() ? activeSidebarRow() : 0;
        const auto* preferred = explicitFocus_ && explicitFocus_->page == page_ &&
            explicitFocus_->overlay == overlay_ && explicitFocus_->pane == pane &&
            focus(explicitFocus_->control.row, explicitFocus_->control.column) ? &explicitFocus_->control : nullptr;
        return home_nav::focused(std::span(controls_.data(), controlCount_), row_, column_, preferred);
    }

    int activeSidebarRow() const {
        return (page_ == Page::Design ? settingsPane_ : systemPane_) + 1;
    }

    void focusActiveSidebar() {
        const auto end = controls_.begin() + controlCount_;
        const auto found = std::find_if(controls_.begin(), end, [&](const Control& item) {
            return sidebarControl(item) && item.row == activeSidebarRow();
        });
        if (found != end) focusControl(*found);
    }

    void focusSidebar(const Control& leaving) {
        contentFocus() = leaving;
        focusActiveSidebar();
    }

    void rememberRenderedFocus() {
        if (const auto* item = focusedControl())
            renderedFocus_ = RenderedFocus{page_, overlay_, splitNavigation() ? activeSidebarRow() : 0, *item};
    }

    void settleRenderedFocus() {
        if (!spatialPage() || !controlCount_ || focusedControl()) return;
        const bool split = splitNavigation();
        if (split && column_ == 0) {
            focusActiveSidebar();
            if (focusedControl()) return;
        }
        const int pane = split ? activeSidebarRow() : 0;
        const bool sameView = renderedFocus_ && renderedFocus_->page == page_ &&
            renderedFocus_->overlay == overlay_ && renderedFocus_->pane == pane &&
            focus(renderedFocus_->control.row, renderedFocus_->control.column);
        const Control* nearest = nullptr;
        int distance = 0;
        if (sameView) {
            const auto& previous = renderedFocus_->control;
            for (const auto& item : std::span(controls_.data(), controlCount_)) {
                if (split && sidebarControl(item) != sidebarControl(previous)) continue;
                if (item.action == previous.action && item.parameter == previous.parameter) {
                    focusControl(item);
                    return;
                }
                const int gap = home_nav::distance(previous.box, item.box);
                if (!nearest || gap < distance) {
                    nearest = &item;
                    distance = gap;
                }
            }
        }
        if (nearest) focusControl(*nearest);
        else if (split) {
            focusActiveSidebar();
            if (!focusedControl()) focusControl(controls_[0]);
        } else focusControl(controls_[0]);
    }

    static bool listRow(const Control& item, Action entry) {
        if (item.action != entry) return false;
        if (entry == Action::Music) return item.parameter >= 0;
        if (entry == Action::SaveTransfer) return item.parameter / 4096 == static_cast<int>(TransferButton::Select);
        if (entry == Action::ExpansionBackupCommand) return item.parameter / 2048 == static_cast<int>(BackupAction::Select);
        return true;
    }

    bool followPagedList(const Control& current, int dy) {
        if (!dy || backupMutation_ || !listRow(current, current.action)) return false;
        Action pager;
        int parameter = dy;
        switch (current.action) {
            case Action::OpenFile: case Action::AppInfo: case Action::CheatEntry: pager = Action::Scroll; break;
            case Action::FavoriteGame: pager = Action::FavoritePage; break;
            case Action::StorageSelect: pager = Action::StoragePage; break;
            case Action::ModOpen: pager = Action::ModPage; break;
            case Action::CheatPreviewEntry: pager = Action::CheatPreviewPage; break;
            case Action::WifiProfileSelect: pager = Action::WifiProfilePage; break;
            case Action::MissionEdit: pager = Action::MissionPage; break;
            case Action::Music:
                pager = Action::Music;
                parameter = dy < 0 ? -5 : -6;
                break;
            case Action::SaveTransfer:
                pager = Action::SaveTransfer;
                parameter = transferParameter(TransferButton::Page, dy);
                break;
            case Action::ExpansionWallpaperFile:
                pager = Action::ExpansionWallpaperCommand;
                parameter = static_cast<int>(dy < 0 ? GalleryAction::Previous : GalleryAction::Next);
                break;
            case Action::ExpansionBackupCommand:
                pager = Action::ExpansionBackupCommand;
                parameter = static_cast<int>(dy < 0 ? BackupAction::Previous : BackupAction::Next) * 2048;
                break;
            case Action::ExpansionCollectionSelect: pager = Action::ExpansionCollectionPage; break;
            case Action::ExpansionCollectionGame: pager = Action::ExpansionCollectionGamesPage; break;
            default: return false;
        }
        const Control* turn = nullptr;
        for (std::size_t i = 0; i < controlCount_; ++i) {
            const auto& item = controls_[i];
            if (listRow(item, current.action) && (item.row - current.row) * dy > 0) return false;
            if (item.action == pager && item.parameter == parameter) turn = &item;
        }
        if (!turn) return false;
        const PendingListFocus next{page_, overlay_, current.action, dy, current.column};
        execute(*turn);
        pendingListFocus_ = next;
        return true;
    }

    void settleListFocus() {
        if (!pendingListFocus_) return;
        const auto state = *pendingListFocus_;
        pendingListFocus_.reset();
        if (state.page != page_ || state.overlay != overlay_) return;
        const Control* best = nullptr;
        for (std::size_t i = 0; i < controlCount_; ++i) {
            const auto& item = controls_[i];
            if (!listRow(item, state.entry)) continue;
            if (!best || (item.row - best->row) * state.direction < 0 ||
                (item.row == best->row && std::abs(item.column - state.column) < std::abs(best->column - state.column)))
                best = &item;
        }
        if (best) {
            focusControl(*best);
            if (best->action == Action::CheatPreviewEntry)
                focusCheatPreview(static_cast<std::size_t>(best->parameter));
        }
    }

    void rememberContentFocus() {
        if (!splitNavigation()) return;
        if (const auto* item = focusedControl(); item && !sidebarControl(*item)) contentFocus() = *item;
    }
