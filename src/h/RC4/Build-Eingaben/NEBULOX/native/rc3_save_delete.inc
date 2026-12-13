    struct SaveDeletion {
        u64 application;
        management::SaveKey key;
        std::string game;
        std::string profile;
        std::string detail;
        Texture avatar{nullptr, SDL_DestroyTexture};
    };
    std::optional<SaveDeletion> saveDeletion_;

    void saveDeleteButton(SDL_Rect box, const char* text, Action action, int row, int column) {
        const bool active = focus(row, column);
        ui_.panel(box, active);
        ui_.centered(text, {box.x + 8, box.y, box.w - 16, box.h}, 22,
                     active ? SDL_Color{255, 184, 187, 255} : SDL_Color{255, 132, 140, 255});
        add(box, action, row, column);
    }

    void prepareSaveDeletion() {
        if (overlay_ != Overlay::SaveTools || page_ != Page::Detail || section_ != Section::Saves ||
            parentalPolicy_.isHidden(ProtectedArea::DeleteSave) || restoreOperation_ || saveDeletion_ ||
            gameDataBusy_ || worker_.busy() || transferWorker_.busy() ||
            saveEntry_ >= report_.entries.size()) return;
        if (native_home::suspendedTitle()) {
            notice("Beende zuerst das laufende oder pausierte Spiel.");
            return;
        }
        const auto& entry = report_.entries[saveEntry_];
        const auto* title = library_->cached(selected_);
        const auto application = library_->idAt(selected_);
        if (!entry.save || !title || !application) return;

        SaveDeletion target{application, *entry.save, title->name, entry.title, entry.detail};
        if (entry.saveBytes) target.detail += " · " + premium::storageSize(entry.saveBytes);
        if (R_SUCCEEDED(accountInitialize(AccountServiceType_System))) {
            AccountProfile profile{};
            const AccountUid uid{{target.key.userLow, target.key.userHigh}};
            if (R_SUCCEEDED(accountGetProfile(&profile, uid))) {
                AccountProfileBase data{};
                if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &data))) {
                    const auto end = std::find(std::begin(data.nickname), std::end(data.nickname), '\0');
                    if (end != std::begin(data.nickname)) target.profile.assign(std::begin(data.nickname), end);
                }
                u32 size = 0;
                if (R_SUCCEEDED(accountProfileGetImageSize(&profile, &size)) && size && size <= 128 * 1024) {
                    std::vector<u8> jpeg(size);
                    u32 loaded = 0;
                    if (R_SUCCEEDED(accountProfileLoadImage(&profile, jpeg.data(), jpeg.size(), &loaded)) &&
                        loaded && loaded <= jpeg.size()) {
                        if (auto* pixels = SDL_RWFromConstMem(jpeg.data(), static_cast<int>(loaded)))
                            target.avatar.reset(IMG_LoadTexture_RW(renderer_, pixels, 1));
                    }
                }
                accountProfileClose(&profile);
            }
            accountExit();
        }
        saveDeletion_.emplace(std::move(target));
        navigation_.blockHeld();
        row_ = column_ = 0;
        controlCount_ = 0;
    }

    void cancelSaveDeletion() {
        saveDeletion_.reset();
        navigation_.blockHeld();
        row_ = 2;
        column_ = 1;
        controlCount_ = 0;
    }

    void saveDeletionDialog() {
        const auto& target = *saveDeletion_;
        const SDL_Color danger{255, 132, 140, 255};
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 208});
        ui_.panel({220, 139, 840, 442});
        ui_.label("Speicherdaten dauerhaft löschen?", 258, 172, 32, danger, 764);
        ui_.line(258, 221, 1022, 221, paletteDivider());
        const int textX = target.avatar ? 351 : 258;
        if (target.avatar) ui_.roundedImage(target.avatar.get(), {258, 245, 76, 76}, 14);
        ui_.label(target.game, textX, 242, 25, White, 1019 - textX, Graphics::Content::Verbatim);
        ui_.label(target.profile, textX, 274, 21, White, 1019 - textX, Graphics::Content::Verbatim);
        ui_.label(target.detail, textX, 306, 18, Muted, 1019 - textX);
        ui_.wrappedLabel("Der ausgewählte Spielstand wird dauerhaft gelöscht. Dieser Vorgang kann nicht rückgängig gemacht werden.",
                         {258, 361, 764, 92}, 22, White);
        refButton({258, 489, 360, 55}, "Abbrechen", Action::Cancel, 0, 0);
        if (!parentalPolicy_.isHidden(ProtectedArea::DeleteSave))
            saveDeleteButton({656, 489, 366, 55}, "Endgültig löschen", Action::SaveDeleteConfirm, 0, 1);
    }

    void confirmSaveDeletion() {
        if (backupMutation_ || overlay_ != Overlay::SaveTools || page_ != Page::Detail || section_ != Section::Saves ||
            !saveDeletion_ || library_->idAt(selected_) != saveDeletion_->application ||
            gameDataBusy_ || worker_.busy() || transferWorker_.busy()) return;
        if (native_home::suspendedTitle()) {
            notice("Beende zuerst das laufende oder pausierte Spiel.");
            return;
        }
        parentalPolicy_ = parental_.policy();
        parentalUnlocks_ &= ~area(ProtectedArea::DeleteSave);
        const bool authorized = allowMask(area(ProtectedArea::Saves) | area(ProtectedArea::DeleteSave));
        parentalUnlocks_ &= ~area(ProtectedArea::DeleteSave);
        if (!authorized || native_home::suspendedTitle() || !saveDeletion_) return;
        const auto result = management::deleteSelectedSave(saveDeletion_->application, saveDeletion_->key);
        cancelSaveDeletion();
        if (R_FAILED(result)) {
            char message[160]{};
            std::snprintf(message, sizeof(message),
                          "Löschung abgelehnt (0x%08X). Prüfe, ob das Spiel beendet ist.", result);
            notice(message);
            return;
        }
        closeOverlay();
        const int previousRow = row_;
        const auto previousPage = reportPage_;
        openManagement(Section::Saves);
        reportPage_ = previousPage;
        saveReloadFocusRow_ = previousRow;
        notice("Ausgewählter Spielstand gelöscht.");
    }
