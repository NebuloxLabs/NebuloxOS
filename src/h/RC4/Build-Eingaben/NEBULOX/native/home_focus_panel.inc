    std::array<std::optional<Control>, 16> settingsFocus_{}, systemFocus_{};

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

    void focusSidebar(const Control& leaving) {
        contentFocus() = leaving;
        row_ = (page_ == Page::Design ? settingsPane_ : systemPane_) + 1;
        column_ = 0;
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
        for (std::size_t i = 0; i < controlCount_; ++i) {
            const auto& item = controls_[i];
            if (focus(item.row, item.column) && !sidebarControl(item)) {
                contentFocus() = item;
                return;
            }
        }
    }
