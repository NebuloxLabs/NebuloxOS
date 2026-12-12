    using ProtectedArea = overclock_pin::Area;
    using ProtectionMask = overclock_pin::Mask;
    using PinStatus = overclock_pin::Status;
    static constexpr int ChangeParentalPin = 16;
    static constexpr int ToggleParental = 9;
    static constexpr int SaveParental = 10;
    static constexpr int ConfirmPinMigration = 11;
    static constexpr int CancelPinMigration = 12;
    static constexpr int LeaveParental = 13;
    static constexpr int EditParental = 14;
    static constexpr int StopRunningCheats = 15;
    static constexpr const char* ProtectedAreaNames[]{
        "Homebrew", "Performance Center", "Dateimanager", "Fan Control",
        "Cheat & Mod Manager", "Update Manager", "Network Shield", "Kritische Datenverwaltung", "Speicherdaten löschen"
    };

    static_assert(std::size(ProtectedAreaNames) == static_cast<unsigned>(ProtectedArea::Count));

    overclock_pin::Manager parental_;
    overclock_pin::Policy parentalPolicy_;
    ProtectionMask parentalUnlocks_ = 0;
    ProtectionMask parentalDraft_ = 0;
    ProtectionMask parentalHiddenDraft_ = 0;
    bool parentalAdmin_ = false;
    bool parentalMigration_ = false;

    static constexpr ProtectionMask area(ProtectedArea value) { return overclock_pin::areaBit(value); }

    bool rawRestricted() const { return parentalPolicy_.restrictRawAccess(); }

    bool areaNeedsPin(ProtectedArea value) const {
        return !(parentalUnlocks_ & area(value)) && parentalPolicy_.requiresPin(value);
    }

    bool allowArea(ProtectedArea value) {
        if (parentalPolicy_.isHidden(value)) {
            notice("Diese Funktion ist ausgeblendet.");
            return false;
        }
        if (!areaNeedsPin(value)) return true;
        finishDashboardRecording();
        const auto title = ui_.localized(ProtectedAreaNames[static_cast<unsigned>(value)]) + " · " +
            ui_.localized("PIN eingeben");
        if (!handlePin(parental_.authorize(value, title.c_str()))) return false;
        parentalUnlocks_ |= area(value);
        return true;
    }

    bool hiddenMask(ProtectionMask mask) const { return (mask & parentalPolicy_.hidden) != 0; }

    bool hiddenAction(Action action, int parameter = 0) const {
        return hiddenMask(actionProtection({{}, action, 0, 0, parameter}));
    }

    bool allowMask(ProtectionMask mask) {
        if (hiddenMask(mask)) {
            notice("Diese Funktion ist ausgeblendet.");
            return false;
        }
        for (unsigned i = 0; mask && i < std::size(ProtectedAreaNames); ++i) {
            const auto value = static_cast<ProtectedArea>(i);
            if ((mask & area(value)) && !allowArea(value)) return false;
        }
        return true;
    }

    void resetParentalDraft() {
        parentalDraft_ = parentalPolicy_.selected;
        parentalHiddenDraft_ = parentalPolicy_.hidden;
        parentalMigration_ = false;
    }

    bool allowRawAccess() {
        if (!rawRestricted()) return true;
        if (parentalPolicy_.status == PinStatus::Unconfigured) {
            notice("Übernimm zuerst die bisherigen PINs in die Kindersicherung.");
            return false;
        }
        if (parentalPolicy_.status == PinStatus::Unavailable) {
            notice("Kindersicherung nicht verfügbar. Geschützte Aktionen sind gesperrt.");
            return false;
        }
        finishDashboardRecording();
        const auto prompt = ui_.localized("PIN für Kindersicherung eingeben");
        return handlePin(parental_.authorizeAdmin(prompt.c_str()));
    }

    static ProtectionMask sectionProtection(Section section) {
        switch (section) {
            case Section::Cheats:
            case Section::Mods: return area(ProtectedArea::Cheats);
            case Section::Updates: return area(ProtectedArea::Updates);
            case Section::Contents:
            case Section::Saves: return area(ProtectedArea::Saves);
            default: return 0;
        }
    }

    static ProtectionMask viewProtection(Page page, int pane, Section section) {
        switch (page) {
            case Page::Apps:
            case Page::AppInfo: return area(ProtectedArea::Homebrew);
            case Page::Cheats: return area(ProtectedArea::Cheats);
            case Page::Files: return area(ProtectedArea::Files);
            case Page::Detail: return sectionProtection(section);
            case Page::System:
                if (pane == 1) return area(ProtectedArea::Performance);
                if (pane == 2) return area(ProtectedArea::Fan);
                return 0;
            case Page::Design:
                if (pane == 5) return area(ProtectedArea::Updates);
                if (pane == DataManagementSettingsPane) return area(ProtectedArea::Saves);
                return 0;
            default: return 0;
        }
    }

    bool protectsUpdateRemoval(bool whole) const {
        if (page_ == Page::Storage) {
            const auto* item = storageSelected();
            return whole || (item && item->selection.type == NcmContentMetaType_Patch);
        }
        return removal_ && (!removal_->content || removal_->content->type == NcmContentMetaType_Patch);
    }

    ProtectionMask removalProtection(bool whole) const {
        return area(ProtectedArea::Saves) | (protectsUpdateRemoval(whole) ? area(ProtectedArea::Updates) : 0);
    }

    ProtectionMask actionProtection(const Control& item) const {
        switch (item.action) {
            case Action::Pane: return viewProtection(page_, item.parameter, section_);
            case Action::System: return viewProtection(Page::System, item.parameter, section_);
            case Action::Manage: return static_cast<unsigned>(item.parameter) < std::size(ManagementSections)
                ? sectionProtection(ManagementSections[item.parameter]) : 0;
            case Action::GameSection: return sectionProtection(static_cast<Section>(item.parameter));
            case Action::ReleaseCheck: return area(ProtectedArea::Updates);
            case Action::StorageRemove: return removalProtection(item.parameter != 0);
            case Action::StorageConfirm: return removalProtection(storageRemoval_ && storageRemoval_->whole);
            case Action::RemoveGameSelect: return removalProtection(true);
            case Action::RemoveContentSelect:
                if (item.parameter >= 0 && static_cast<std::size_t>(item.parameter) < report_.entries.size()) {
                    const auto& content = report_.entries[item.parameter].installed;
                    if (content && content->type == NcmContentMetaType_Patch)
                        return area(ProtectedArea::Saves) | area(ProtectedArea::Updates);
                }
                return area(ProtectedArea::Saves);
            case Action::RemoveConfirm: return removalProtection(false);
            case Action::ForgetGameCard: return area(ProtectedArea::Saves);
            case Action::Apps:
            case Action::Reload:
            case Action::AppInfo:
            case Action::LaunchApp:
            case Action::Hekate: return area(ProtectedArea::Homebrew);
            case Action::UsbFileTransfer: return area(ProtectedArea::Files) | area(ProtectedArea::Homebrew);
            case Action::Files: return area(ProtectedArea::Files);
            case Action::Preference: return item.parameter == 2 ? area(ProtectedArea::Files) : 0;
            case Action::Cheats: return area(ProtectedArea::Cheats);
            case Action::Parent: return page_ == Page::Files ? area(ProtectedArea::Files) : 0;
            case Action::OpenFile: return page_ == Page::Files ? area(ProtectedArea::Files) : 0;
            case Action::ClockConfigure:
            case Action::ClockAdjust:
            case Action::ClockApply:
            case Action::ClockResetOpen:
            case Action::ClockResetApply: return area(ProtectedArea::Performance);
            case Action::FanRefresh:
            case Action::FanBoost:
            case Action::FanAutomatic: return area(ProtectedArea::Fan);
            case Action::CheatTab:
            case Action::CheatEntry:
            case Action::Search:
            case Action::RefreshCheats:
            case Action::ApplyCheat:
            case Action::CheatOnline:
            case Action::CheatSd:
            case Action::CheatPreviewEntry:
            case Action::CheatPreviewPage:
            case Action::CheatCodePage:
            case Action::CheatCommit:
            case Action::CheatInstall:
            case Action::CheatStartup:
            case Action::CheatSelectAll:
            case Action::CheatInstallOnline:
            case Action::CheatDisableAll:
            case Action::ModToggle:
            case Action::ModOnline:
            case Action::ModImport:
            case Action::ModOpen:
            case Action::ModBack:
            case Action::ModResult:
            case Action::ModPage:
            case Action::ModTask:
            case Action::ModChange:
            case Action::ModConfirm: return area(ProtectedArea::Cheats);
            case Action::ModFiles: return area(ProtectedArea::Cheats) | area(ProtectedArea::Files);
            case Action::ShieldOpen:
            case Action::ShieldView:
            case Action::ShieldOperation:
            case Action::ShieldBackup:
            case Action::ShieldRestore: return area(ProtectedArea::Shield);
            case Action::SaveDeleteConfirm: return area(ProtectedArea::Saves) | area(ProtectedArea::DeleteSave);
            case Action::SaveTransfer:
            case Action::SaveSelect:
            case Action::SaveBackup:
            case Action::SaveRestore:
            case Action::SaveRestoreConfirm: return area(ProtectedArea::Saves);
            default: return 0;
        }
    }

    bool paneNeedsPin(Page page, int pane) const {
        if (page != Page::Design && page != Page::System) return false;
        const auto mask = viewProtection(page, pane, Section::Overview);
        for (unsigned i = 0; mask && i < std::size(ProtectedAreaNames); ++i) {
            const auto value = static_cast<ProtectedArea>(i);
            if ((mask & area(value)) && areaNeedsPin(value)) return true;
        }
        return false;
    }

    ProtectionMask currentProtection() const {
        const auto pane = page_ == Page::System ? systemPane_ : settingsPane_;
        auto mask = viewProtection(page_, pane, section_);
        switch (overlay_) {
            case Overlay::NetworkShield: mask |= area(ProtectedArea::Shield); break;
            case Overlay::SaveTools:
            case Overlay::SaveTransfer: mask |= area(ProtectedArea::Saves); break;
            case Overlay::StorageRemoval:
            case Overlay::RemoveGameContent: mask |= area(ProtectedArea::Saves) | area(ProtectedArea::Updates); break;
            case Overlay::CheatWorkflow:
            case Overlay::ModManager: mask |= area(ProtectedArea::Cheats); break;
            default: break;
        }
        return mask;
    }

    void reconcileParental() {
        parentalUnlocks_ &= currentProtection();
        if (page_ != Page::Design || settingsPane_ != ParentalSettingsPane) closeParentalEditor();
    }

    void sealParental() {
        if (parentalUnlocks_ || parentalAdmin_ || parentalMigration_) {
            parentalUnlocks_ = 0;
            closeParentalEditor();
            if (library_) goHome();
        }
    }

    void closeParentalEditor() {
        if (!parentalAdmin_ && !parentalMigration_) return;
        parental_.lockSettings();
        parentalAdmin_ = false;
        resetParentalDraft();
    }

    bool parentalContentFocused() const {
        return overlay_ == Overlay::None && page_ == Page::Design &&
               settingsPane_ == ParentalSettingsPane && column_ > 0;
    }

    void parentalView(int x) {
        if (parentalPolicy_.status == PinStatus::Unavailable) {
            ui_.wrappedLabel("Kindersicherung nicht verfügbar. Geschützte Aktionen sind gesperrt.",
                             {x, 154, 802, 58}, 22, Muted);
            refButton({x, 537, 389, 53}, "Zurück", Action::ParentalCommand, 6, 1, -1, LeaveParental);
            return;
        }
        if (parentalMigration_) {
            ui_.wrappedLabel("Bestätige die Übernahme. Gib die bisherigen PINs und anschließend deine neue vierstellige PIN ein.",
                             {x, 151, 800, 95}, 22, White);
            refButton({x, 271, 370, 51}, "Abbrechen", Action::ParentalCommand, 3, 1, -1, CancelPinMigration);
            refButton({x + 399, 271, 399, 51}, "Alt-PINs übernehmen", Action::ParentalCommand, 3, 2, -1, ConfirmPinMigration);
            return;
        }
        if (!parentalAdmin_) {
            const bool configured = parentalPolicy_.status == PinStatus::Protected;
            const bool legacy = !configured && parentalPolicy_.selected;
            const bool enabled = parentalPolicy_.enabled || legacy;
            ui_.label(enabled ? "Kindersicherung · Aktiviert" : "Kindersicherung · Deaktiviert",
                      x, 156, 26, enabled ? Cyan : White, 790);
            if (legacy) {
                ui_.wrappedLabel("Die bisherigen PIN-Sperren bleiben aktiv, bis du sie übernommen hast.",
                                 {x, 205, 800, 80}, 22, White);
            } else if (configured) {
                unsigned selected = 0;
                for (unsigned i = 0; i < std::size(ProtectedAreaNames); ++i)
                    selected += (parentalPolicy_.selected & area(static_cast<ProtectedArea>(i))) != 0;
                ui_.label(ui_.localized("Ausgewählte Funktionen") + " · " + std::to_string(selected),
                          x, 207, 22, Muted, 790);
            }
            refButton({x, 322, 390, 52}, legacy ? "Alt-PINs übernehmen" :
                      enabled ? "PIN-Schutz deaktivieren" : "PIN-Schutz aktivieren",
                      Action::ParentalCommand, 3, 1, -1, configured ? ToggleParental : ChangeParentalPin);
            if (configured)
                refButton({x + 410, 322, 389, 52}, "Schutz bearbeiten", Action::ParentalCommand, 3, 2, -1, EditParental);
            if (configured && !enabled)
                ui_.wrappedLabel("Ohne aktiven PIN-Schutz können andere Personen die Sichtbarkeit ändern.",
                                 {x, 402, 799, 71}, 21, Muted);
            refButton({x, 537, 389, 53}, "Zurück", Action::ParentalCommand, 6, 1, -1, LeaveParental);
            return;
        }
        ui_.label("Sichtbarkeit & PIN-Schutz", x, 165, 22, White, 389);
        refButton({x + 410, 152, 389, 50}, "PIN ändern", Action::ParentalCommand, 1, 2, -1, ChangeParentalPin);
        for (unsigned i = 0; i < std::size(ProtectedAreaNames); ++i) {
            const auto bit = area(static_cast<ProtectedArea>(i));
            const bool deletion = i == static_cast<unsigned>(ProtectedArea::DeleteSave);
            const char* mode = (parentalHiddenDraft_ & bit) ? (deletion ? "Ausgeblendet" : "Ausblenden") :
                (parentalDraft_ & bit) ? (deletion ? "PIN erforderlich" : "PIN-Schutz") : (deletion ? "Erlaubt" : "Anzeigen");
            const int column = i % 2, row = i / 2;
            tile({x + column * 410, 211 + row * 57, 389, 52},
                 ProtectedAreaNames[i], mode, Action::ParentalCommand,
                 row + 2, column + 1, static_cast<int>(i));
        }
        ui_.label("Das Ausblenden beendet keine laufenden Cheats und wirkt in NEBULØX.",
                  x, 508, 17, Muted, 790);
        refButton({x, 537, 389, 53}, "Änderungen speichern", Action::ParentalCommand, 7, 1, -1, SaveParental);
        refButton({x + 410, 537, 389, 53}, "Abbrechen", Action::ParentalCommand, 7, 2, -1, LeaveParental);
        if (native_home::suspendedTitle())
            refButton({x, 600, 389, 43}, "Laufende Cheats deaktivieren", Action::ParentalCommand, 8, 1, -1, StopRunningCheats);
    }

    void stopParentalCheats() {
        const auto title = native_home::suspendedTitle();
        if (!parentalAdmin_ || !title || expansionTask_.busy() || worker_.busy()) return;
        if (!expansionTask_.start([this, title] {
            const auto view = shared_cheats::load(title);
            if (!view.process || view.build.empty())
                return std::function<void()>([this] { notice("Kein eindeutig bestätigter laufender Cheat-Prozess."); });
            if (!view.liveEnabledCount.value_or(0))
                return std::function<void()>([this] { notice("Keine umschaltbaren Cheats aktiv."); });
            shared_cheats::Workflow request{};
            request.operation = shared_cheats::Operation::DisableAll;
            request.title = title;
            request.process = view.process;
            request.build = view.build;
            request.confirmed = true;
            const std::atomic_bool cancelled{false};
            auto result = shared_cheats::runWorkflow(request, cancelled);
            return std::function<void()>([this, message = std::move(result.message)] { notice(message); });
        })) notice("Die Cheat-Prüfung konnte nicht gestartet werden.");
    }

    void parentalCommand(int command) {
        if (page_ != Page::Design || settingsPane_ != ParentalSettingsPane) return;
        const auto status = parentalPolicy_.status;
        if (command == LeaveParental) {
            if (parentalAdmin_ || parentalMigration_) {
                closeParentalEditor();
                row_ = 3;
                column_ = 1;
            } else {
                row_ = ParentalSettingsPane + 1;
                column_ = 0;
            }
        } else if (command == EditParental && status == PinStatus::Protected && !parentalAdmin_) {
            if (parentalPolicy_.enabled) finishDashboardRecording();
            const auto prompt = ui_.localized("PIN für Kindersicherung eingeben");
            if (!handlePin(parental_.unlockSettings(prompt.c_str()))) return;
            resetParentalDraft();
            parentalAdmin_ = true;
        } else if (command == ToggleParental && status == PinStatus::Protected && !parentalAdmin_) {
            parental_.lockSettings();
            if (parentalPolicy_.enabled) finishDashboardRecording();
            const auto prompt = ui_.localized("Änderung mit PIN bestätigen");
            if (!handlePin(parental_.savePolicy(!parentalPolicy_.enabled, parentalPolicy_.selected, prompt.c_str()))) return;
            parentalPolicy_ = parental_.policy();
            parentalUnlocks_ = 0;
            notice("Kindersicherung gespeichert.");
        } else if (command == CancelPinMigration) {
            closeParentalEditor();
        } else if ((command == ChangeParentalPin && (status == PinStatus::Unconfigured || parentalAdmin_)) ||
                   (command == ConfirmPinMigration && parentalMigration_)) {
            if (command == ChangeParentalPin && status == PinStatus::Unconfigured && parentalPolicy_.selected) {
                parentalMigration_ = true;
            } else {
                finishDashboardRecording();
                const auto current = ui_.localized("Aktuelle PIN eingeben");
                const auto newPin = ui_.localized("Neue PIN · vier Ziffern");
                const auto confirm = ui_.localized("Neue PIN bestätigen");
                const auto result = parental_.configure(current.c_str(), newPin.c_str(), confirm.c_str());
                closeParentalEditor();
                controlCount_ = 0;
                if (!handlePin(result)) return;
                parentalPolicy_ = parental_.policy();
                parentalUnlocks_ = 0;
                notice("Die PIN wurde gespeichert.");
            }
        } else if (parentalAdmin_ && status == PinStatus::Protected) {
            if (command == StopRunningCheats) stopParentalCheats();
            else if (command >= 0 && command < static_cast<int>(std::size(ProtectedAreaNames))) {
                const auto bit = area(static_cast<ProtectedArea>(command));
                if (parentalHiddenDraft_ & bit) parentalHiddenDraft_ &= ~bit;
                else if (parentalDraft_ & bit) {
                    parentalDraft_ &= ~bit;
                    if (overclock_pin::HideableAreas & bit) parentalHiddenDraft_ |= bit;
                } else parentalDraft_ |= bit;
            } else if (command == SaveParental) {
                const auto prompt = ui_.localized("Änderung mit PIN bestätigen");
                const auto result = parental_.savePolicy(parentalPolicy_.enabled, parentalDraft_, prompt.c_str(), parentalHiddenDraft_);
                closeParentalEditor();
                controlCount_ = 0;
                if (!handlePin(result)) return;
                parentalPolicy_ = parental_.policy();
                parentalUnlocks_ = 0;
                notice("Kindersicherung gespeichert.");
            }
        }
        controlCount_ = 0;
    }
