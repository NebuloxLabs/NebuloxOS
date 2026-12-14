    enum class UpdateDialog { Offer, Notes, Confirm, Clean, Restart, SecurityError };
    enum class UpdateWork { Resources, Check, Read, Fetch, Install, Erase };
    std::optional<home_update::ResourceState> installedResources_;
    std::string lastGitHubVersion_;
    std::optional<network_shield::HttpsScope> verifiedUpdateScope_;
    UpdateDialog updateNotesReturn_ = UpdateDialog::Offer;
    std::optional<UpdateDialog> updateDialog_;
    std::optional<UpdateDialog> updatePendingDialog_;
    home_update::Report updateOffer_{home_update::Status::Missing};
    home_update::Report updateVerified_{home_update::Status::Missing};
    home_update::Report updateInstalled_{home_update::Status::Missing};
    std::optional<UpdateWork> updateWork_;
    std::optional<Control> updateCheckFocus_;
    std::atomic_uint updatePercent_{0};
    std::string updateStatus_;
    Uint64 nextUpdateCheck_ = 0;
    std::size_t updateNotesPage_ = 0;
    bool updateNotificationPending_ = false, updateRecovery_ = false;

    bool updateCanStart() const {
        return !updatesBusy_ && !worker_.busy() && !download_.busy() && !moduleInstaller_.busy() &&
            !transferWorker_.busy() && !expansionTask_.busy() && !recorder_.busy() &&
            !shieldWriting() && !removalBusy_ && !gameDataBusy_ && !modBusyWriting_;
    }

    static const char* updateError(home_update::Status status) {
        using home_update::Status;
        switch (status) {
            case Status::Current: return "Kein neueres kompatibles HOME-Update verfügbar.";
            case Status::Network: return "GitHub-Abruf fehlgeschlagen. Verbindung und Datum prüfen.";
            case Status::SignatureInvalid: return "Die Signatur des Update-Pakets ist ungültig.";
            case Status::PayloadInvalid: return "Die HOME-Nutzlast stimmt nicht mit der signierten Prüfsumme überein.";
            case Status::VersionOnly: return "Öffentliche GitHub-Version gelesen. Keine Paketfreigabe geprüft.";
            case Status::OnlineDisabled: return "Online-Updates sind bis zur Übergangsabnahme deaktiviert.";
            case Status::Untrusted: return "Paket abgelehnt. Signatur, Metadaten oder Prüfsumme sind ungültig.";
            case Status::NoPublicRelease: return "In der offiziellen Quelle ist kein öffentlicher Release abrufbar.";
            case Status::Missing: return "Kein signiertes Update-Paket gefunden. Für lokale Updates NEBULOX/updates prüfen.";
            case Status::Incompatible: return "Das Update passt nicht zu dieser HOME-Version oder SD-Installation.";
            case Status::RecoveryBackend: return "Der geprüfte Recovery-Startpfad fehlt. Das HOME-Update wurde nicht installiert.";
            case Status::Environment: return "Für diese Installation muss emuMMC bestätigt sein.";
            case Status::Storage: return "SD-Zugriff fehlgeschlagen. Freien Speicher und SD-Karte prüfen.";
            case Status::RolledBack: return "Installation fehlgeschlagen. Der vorherige Stand wurde wiederhergestellt.";
            case Status::Recovery: return "Automatischer Rückfall fehlgeschlagen. Dateien auf der microSD anhand des Sicherungsprotokolls prüfen.";
            case Status::Ready: case Status::Installed: return "";
        }
        return "";
    }

    void openUpdateDialog(UpdateDialog dialog) {
        updateDialog_ = dialog;
        if (overlay_ != Overlay::HomeUpdate) showGlassDialog(Overlay::HomeUpdate);
        else { row_ = column_ = 0; controlCount_ = 0; }
    }

    void queueUpdateDialog(UpdateDialog dialog) {
        if (overlay_ == Overlay::HomeUpdate ||
            (overlay_ == Overlay::None && page_ == Page::Design && settingsPane_ == UpdatesSettingsPane)) openUpdateDialog(dialog);
        else updatePendingDialog_ = dialog;
    }

    void updateBack() {
        if (overlay_ != Overlay::HomeUpdate || updatesBusy_) return;
        if (updateDialog_ == UpdateDialog::Offer && updateOffer_.offer) {
            preferences_.dismissedUpdate = updateOffer_.offer->target;
            updateNotificationPending_ = false;
            savePreferences();
        } else if (updateDialog_ == UpdateDialog::Notes) {
            openUpdateDialog(updateNotesReturn_);
            return;
        } else if (updateDialog_ == UpdateDialog::Clean) {
            openUpdateDialog(UpdateDialog::Restart);
            return;
        }
        updateDialog_.reset();
        closeOverlay();
    }

    void startUpdateWork(UpdateWork work, bool automatic = false) {
        if (!updateCanStart()) {
            if (!automatic) notice("Eine andere Aufgabe läuft. Bitte danach erneut versuchen.");
            return;
        }
        if (work == UpdateWork::Install && (updateInstalled_.offer || updateRecovery_ ||
                updateVerified_.status != home_update::Status::Ready)) return;
        if (work == UpdateWork::Fetch && !home_update::OnlineInstallEnabled) {
            if (!automatic) updateStatus_ = updateError(home_update::Status::OnlineDisabled);
            return;
        }
        if (work == UpdateWork::Check) {
            verifiedUpdateScope_.reset();
            updateStatus_.clear();
        }
        if (work == UpdateWork::Check || work == UpdateWork::Fetch) {
            if (!onlineAllowed([this, work, automatic] { startUpdateWork(work, automatic); }, automatic)) return;
        }
        if (!automatic && (work == UpdateWork::Check || work == UpdateWork::Read) &&
            page_ == Page::Design && settingsPane_ == UpdatesSettingsPane && overlay_ == Overlay::None) {
            const auto* item = focusedControl();
            if (item && item->action == Action::ReleaseCheck) updateCheckFocus_ = *item;
        }
        updatePercent_.store(0, std::memory_order_relaxed);
        updateWork_ = work;
        const auto scope = shieldHttpsScope();
        auto job = work == UpdateWork::Fetch ? updateOffer_ :
            work == UpdateWork::Erase ? updateInstalled_ : updateVerified_;
        updatesBusy_ = expansionTask_.start([this, work, automatic, scope, job = std::move(job)] {
            using namespace home_update;
            Report result{Status::Missing};
            switch (work) {
                case UpdateWork::Resources: break;
                case UpdateWork::Check: result = latest(); break;
                case UpdateWork::Read: result = check(LocalFile); break;
                case UpdateWork::Fetch: result = download(job, updatePercent_); break;
                case UpdateWork::Install: result = install(job, updatePercent_); break;
                case UpdateWork::Erase:
                    result.status = deleteDownload(job) ? Status::Installed : Status::Storage;
                    break;
            }
            auto resources = installedResources();
            auto cachedVersion = work == UpdateWork::Resources ? cachedGitHubVersion() : std::string{};
            return [this, work, automatic, scope, result = std::move(result),
                    resources = std::move(resources), cachedVersion = std::move(cachedVersion)]() mutable {
                updatesBusy_ = false;
                updateWork_.reset();
                const auto focusBeforeCheck = std::exchange(updateCheckFocus_, std::nullopt);
                if (focusBeforeCheck && page_ == Page::Design && settingsPane_ == UpdatesSettingsPane &&
                    overlay_ == Overlay::None && (focus(activeSidebarRow(), 0) ||
                                                   focus(focusBeforeCheck->row, focusBeforeCheck->column)))
                    focusControl(*focusBeforeCheck);
                installedResources_ = std::move(resources);
                if (installedResources_->recovery) {
                    updateRecovery_ = true;
                    updateOffer_ = {Status::Missing};
                    updateNotificationPending_ = false;
                }
                if (work == UpdateWork::Resources) {
                    if (lastGitHubVersion_.empty()) lastGitHubVersion_ = std::move(cachedVersion);
                    return;
                }
                if (result.status == Status::Current) {
                    updateOffer_ = {Status::Missing};
                    updateVerified_ = {Status::Missing};
                    updateNotificationPending_ = false;
                    if (overlay_ == Overlay::HomeUpdate) {
                        updateDialog_.reset();
                        closeOverlay();
                    }
                }
                const bool ready = result.status == Status::Ready;
                updateStatus_ = updateError(result.status);
                if (result.status == Status::Recovery) {
                    updateRecovery_ = true;
                    updateNotificationPending_ = false;
                    if (!result.storage.backupDir.empty()) updateStatus_ += " Sicherung: " + result.storage.backupDir;
                }
                if (work == UpdateWork::Check) {
                    if (!result.checkedGitHubVersion.empty()) {
                        lastGitHubVersion_ = std::move(result.checkedGitHubVersion);
                        verifiedUpdateScope_ = scope;
                        if (result.status == Status::Current) updateStatus_.clear();
                    } else if (result.status == Status::Current) {
                        updateStatus_ = "Keine kompatible GitHub-Version verifiziert.";
                    }
                    const bool contacted = ready || result.status == Status::VersionOnly || result.status == Status::Current ||
                        result.status == Status::Missing || result.status == Status::NoPublicRelease;
                    if (contacted || result.status == Status::Network) noteShieldHttps(scope, contacted);
                    nextUpdateCheck_ = SDL_GetTicks64() + (contacted ? 6 * 60 : 15) * 60 * 1000ULL;
                    if (ready) {
                        updateOffer_ = std::move(result);
                        updateStatus_ = "Signiertes Native-HOME-Update verfügbar.";
                        if (!automatic) queueUpdateDialog(UpdateDialog::Offer);
                        else updateNotificationPending_ = preferences_.dismissedUpdate != updateOffer_.offer->target;
                    } else if (result.status != Status::Network) {
                        updateOffer_ = {Status::Missing};
                        updateNotificationPending_ = false;
                    }
                    return;
                }
                if (work == UpdateWork::Fetch) {
                    if (ready || result.status == Status::Network) noteShieldHttps(scope, ready);
                    if (!ready) verifiedUpdateScope_.reset();
                }
                if (work == UpdateWork::Install && result.status == Status::Untrusted) {
                    updateVerified_ = {Status::Missing};
                    if (overlay_ == Overlay::HomeUpdate) {
                        updateDialog_.reset();
                        closeOverlay();
                    }
                }
                if (result.status == Status::SignatureInvalid || result.status == Status::PayloadInvalid) {
                    updateVerified_ = {Status::Missing};
                    updateOffer_ = {Status::Missing};
                    updateNotificationPending_ = false;
                    queueUpdateDialog(UpdateDialog::SecurityError);
                    return;
                }
                if ((work == UpdateWork::Read || work == UpdateWork::Fetch) && ready) {
                    updateVerified_ = std::move(result);
                    updateStatus_ = work == UpdateWork::Fetch
                        ? "Download · 100 % · Native HOME wird gesichert."
                        : "Native HOME wird gesichert.";
                    queueUpdateDialog(UpdateDialog::Confirm);
                } else if (work == UpdateWork::Install && result.status == Status::Installed) {
                    updateInstalled_ = std::move(result);
                    updateVerified_ = {Status::Missing};
                    updateOffer_ = {Status::Missing};
                    updateNotificationPending_ = false;
                    updateStatus_ = "Installation geprüft. Neustart erforderlich.";
                    queueUpdateDialog(updateInstalled_.file == LocalFile ? UpdateDialog::Restart : UpdateDialog::Clean);
                } else if (work == UpdateWork::Erase) {
                    updateStatus_ = result.status == Status::Installed ? "Download gelöscht." : "Die Download-Datei konnte nicht gelöscht werden.";
                    queueUpdateDialog(UpdateDialog::Restart);
                }
            };
        });
        if (!updatesBusy_) {
            updateCheckFocus_.reset();
            updateWork_.reset();
            updateStatus_ = "Aufgabe konnte nicht gestartet werden.";
        }
    }

    void pollUpdates(Uint64 tick) {
        if (!canCheckGitHub()) verifiedUpdateScope_.reset();
        if (updatePendingDialog_ && overlay_ == Overlay::None && page_ == Page::Design &&
                settingsPane_ == UpdatesSettingsPane) {
            const auto dialog = *updatePendingDialog_;
            updatePendingDialog_.reset();
            openUpdateDialog(dialog);
        }
        if (!installedResources_ && overlay_ == Overlay::None && page_ == Page::Home &&
                !pendingGameHandoff_ && updateCanStart()) {
            startUpdateWork(UpdateWork::Resources, true);
            return;
        }
        const auto recovery = home_update::currentBootRecovery().status;
        if (recovery == home_recovery::Status::BootTrial || recovery == home_recovery::Status::Manual) return;
        if (!preferences_.autoUpdate || updateInstalled_.offer || updateRecovery_ ||
                overlay_ != Overlay::None || page_ != Page::Home || pendingGameHandoff_) return;
        if (updateNotificationPending_ && updateOffer_.offer && !updatesBusy_) {
            updateNotificationPending_ = false;
            openUpdateDialog(UpdateDialog::Offer);
            return;
        }
        if (tick < nextUpdateCheck_ || (metrics_.network != "WLAN" && metrics_.network != "LAN") ||
                shieldMode_ != ShieldMode::Default || shieldInternetPaused_ || !updateCanStart()) return;
        nextUpdateCheck_ = tick + 60 * 1000;
        startUpdateWork(UpdateWork::Check, true);
    }

    void drawUpdateProgress(int x, int y, int width) {
        if (updatesBusy_ && updateWork_) {
            const auto percent = updatePercent_.load(std::memory_order_relaxed);
            const auto work = *updateWork_;
            std::string phase;
            switch (work) {
                case UpdateWork::Resources: phase = "Installierte Ressourcen werden geprüft …"; break;
                case UpdateWork::Check: phase = "Öffentliche GitHub-Version wird gelesen …"; break;
                case UpdateWork::Read: phase = "Signatur und SHA-256 werden geprüft …"; break;
                case UpdateWork::Fetch:
                    phase = ui_.localized("Download · ") + std::to_string(percent) + " %";
                    if (percent == 100) phase += ui_.localized(" · Paket wird geprüft …");
                    break;
                case UpdateWork::Install: phase = ui_.localized("Sicherung und Installation · ") + std::to_string(percent) + " %"; break;
                case UpdateWork::Erase: phase = "Download wird gelöscht …"; break;
            }
            ui_.label(phase, x, y, 22, White, width);
            if (work == UpdateWork::Fetch || work == UpdateWork::Install)
                track({x, y + 30, width, 11}, percent / 100.0f);
        } else if (!updateStatus_.empty()) {
            ui_.wrappedLabel(updateStatus_, {x, y, width, 44}, 18, White);
        }
    }

    const char* resourceVersionLabel() const {
        if (!installedResources_) return "Wird geprüft …";
        if (installedResources_->recovery) return "Wiederherstellung erforderlich";
        return installedResources_->version.empty() ? "Keine" : installedResources_->version.c_str();
    }

    bool canCheckGitHub() const {
        return (metrics_.network == "WLAN" || metrics_.network == "LAN") &&
               shieldMode_ == ShieldMode::Default && !shieldInternetPaused_;
    }

    bool hasFreshGitHubVersion() const {
        return canCheckGitHub() && verifiedUpdateScope_ && *verifiedUpdateScope_ == shieldHttpsScope() &&
               SDL_GetTicks64() < nextUpdateCheck_ && !lastGitHubVersion_.empty();
    }

    bool hasKnownGitHubUpdate() const {
        return hasFreshGitHubVersion() && home_update::newer(lastGitHubVersion_, NEBULOX_RELEASE_VERSION);
    }

    void updateSettings(int x) {
        infoLine("Native HOME", NEBULOX_RELEASE_DISPLAY, x, 154, 798);
        ui_.label("Installierte Ressourcen", x, 200, 22, Muted, 290);
        ui_.label(resourceVersionLabel(), x + 296, 200, 22, White, 502);
        const bool currentCheck = hasFreshGitHubVersion();
        const bool available = hasKnownGitHubUpdate();
        std::string checkedVersion = lastGitHubVersion_.empty() ? "–" : lastGitHubVersion_;
        if (!lastGitHubVersion_.empty() && !currentCheck) checkedVersion += ui_.localized(" · frühere Prüfung");
        ui_.label("Geprüfte GitHub-Version", x, 236, 22, Muted, 290);
        ui_.label(checkedVersion, x + 296, 236, 22, White, 502, Graphics::Content::Localized);
        ui_.label("Neuere öffentliche Version", x, 272, 18, Muted, 290);
        ui_.label(available ? lastGitHubVersion_ + ui_.localized(" · nur Versionsinfo") : "–", x + 296, 270, 22,
                  available ? Cyan : Muted, 502, Graphics::Content::Localized);
        ui_.label("Updatequelle", x, 314, 18, Muted, 290);
        ui_.label(home_update::Repository, x + 296, 314, 18, White, 502, Graphics::Content::Verbatim);
        using namespace update_settings_controls;
        const auto recovery = home_update::currentBootRecovery().status;
        const bool trial = recovery == home_recovery::Status::BootTrial;
        const bool recovering = updateRecovery_ || recovery == home_recovery::Status::Manual;
        if (trial) {
            ui_.label("HOME gestartet. Bitte bestätige, dass die Version funktioniert.", x, 350, 18, Cyan, 790);
        } else if (recovering && updateStatus_.empty()) {
            ui_.label("Wiederherstellung erforderlich. microSD am PC prüfen.", x, 350, 18, Muted, 790);
        } else if (updatesBusy_ || !updateStatus_.empty()) {
            drawUpdateProgress(x, 350, 790);
        }
        if (!home_update::OnlineInstallEnabled)
            ui_.label("Online-Installation gesperrt. Die Versionsprüfung bleibt verfügbar.", x, 403, 18, Muted, 790);
        else if (!canCheckGitHub())
            ui_.label("Online-Prüfung derzeit nicht möglich.", x, 403, 18, Muted, 790);

        for (const auto& control : controls(home_update::OnlineInstallEnabled, updatesBusy_, recovering,
                                              trial, updateInstalled_.offer.has_value(), available)) {
            const SDL_Rect box{x + (control.column - 1) * 405, 443 + (control.row - 1) * 64, 385, 52};
            const char* label = "";
            switch (control.command) {
                case Automatic: label = preferences_.autoUpdate ? "Automatische Prüfung · Ein" : "Automatische Prüfung · Aus"; break;
                case CheckOnline: label = "Auf Updates prüfen"; break;
                case CheckLocal: label = "Lokales Update prüfen"; break;
                case InstallOnline: label = "Update installieren"; break;
                case Restart: label = "Neustart"; break;
                case ConfirmBoot: break;
            }
            if (control.enabled) refButton(box, label, Action::ReleaseCheck, control.row, control.column, -1, control.command);
            else {
                ui_.panel(box);
                ui_.centered(label, {box.x + 8, box.y, box.w - 16, box.h}, 18, Muted);
            }
        }
        if (trial && home_update::canConfirmRecoveryBoot() && !updatesBusy_)
            refButton({x, 577, 385, 52}, "HOME-Start bestätigen", Action::ReleaseCheck, 3, 1, -1, ConfirmBoot);

    }

    static constexpr std::size_t UpdateNotesRows = 6;
    static constexpr std::size_t UpdateNoteColumns = 57;

    std::vector<std::string_view> updateNoteLines(std::string_view rest) const {
        std::vector<std::string_view> lines;
        while (!rest.empty()) {
            std::size_t end = 0, space = rest.npos, columns = 0;
            while (end < rest.size() && rest[end] != '\n' && columns < UpdateNoteColumns) {
                if (rest[end] == ' ') space = end;
                ++end;
                while (end < rest.size() && (static_cast<unsigned char>(rest[end]) & 0xC0) == 0x80) ++end;
                ++columns;
            }
            if (end < rest.size() && rest[end] != '\n' && space != rest.npos && space != 0) end = space;
            lines.emplace_back(rest.substr(0, end));
            rest.remove_prefix(end);
            if (!rest.empty() && (rest.front() == '\n' || rest.front() == ' ')) rest.remove_prefix(1);
        }
        return lines;
    }

    void renderUpdateDialog() {
        if (!updateDialog_) return;
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({100, 75, 1080, 570});
        const auto kind = *updateDialog_;
        if (kind == UpdateDialog::SecurityError) {
            ui_.label("Update aus Sicherheitsgründen abgelehnt", 135, 105, 34, White, 1010);
            ui_.line(135, 161, 1145, 161, paletteDivider());
            ui_.label(updateStatus_, 135, 218, 22, White, 1010);
            ui_.label("Native HOME bleibt installiert. Verwende ein unverändertes, offiziell signiertes Paket.",
                      135, 264, 19, Muted, 1010);
            refButton({135, 566, 260, 50}, "Verstanden", Action::ReleaseCheck, 0, 0, -1, 10);
            return;
        }
        const auto detailSource = kind == UpdateDialog::Notes ? updateNotesReturn_ : kind;
        const auto* report = detailSource == UpdateDialog::Confirm ? &updateVerified_ :
            (kind == UpdateDialog::Clean || kind == UpdateDialog::Restart) ? &updateInstalled_ : &updateOffer_;
        if (!report->offer) {
            drawUpdateProgress(135, 480, 1010);
            refButton({135, 566, 260, 50}, "Schließen", Action::ReleaseCheck, 0, 0, -1, 10);
            return;
        }
        const auto& offer = *report->offer;
        const char* title = "Neues Update verfügbar!";
        if (kind == UpdateDialog::Notes) title = "Änderungen in diesem Update";
        if (kind == UpdateDialog::Confirm) title = "Signiertes NEBULØX-Update installieren?";
        if (kind == UpdateDialog::Clean) title = "Heruntergeladene Update-Dateien löschen?";
        if (kind == UpdateDialog::Restart) title = "Native HOME installiert";
        ui_.label(title, 135, 105, 34, White, 1010);
        ui_.line(135, 161, 1145, 161, paletteDivider());
        const auto line = [this](const std::string& value, int x, int y, int width, SDL_Color color = White,
                                 Graphics::Content content = Graphics::Content::Interface) {
            ui_.label(value, x, y, 18, color, width, content);
        };
        const bool finished = kind == UpdateDialog::Clean || kind == UpdateDialog::Restart;
        const bool verified = detailSource == UpdateDialog::Confirm || finished;
        const bool isOnline = report->file != home_update::LocalFile;
        ui_.label("Native-HOME-Update", 135, 174, 26, White, 1010);
        line(std::string("Native HOME · ") + NEBULOX_RELEASE_VERSION, 135, 213, 309);
        line(ui_.localized("Ressourcen · ") + ui_.localized(resourceVersionLabel()), 450, 213, 387);
        line(ui_.localized(finished ? "Installiertes Update · " : "Verfügbares Update · ") + offer.target, 850, 213, 295);
        line(ui_.localized("Veröffentlicht · ") + offer.date, 135, 243, 470);
        line(ui_.localized(isOnline ? "Downloadgröße · " : "Paketgröße · ") +
             std::to_string(report->downloadBytes) + " Bytes", 650, 243, 495);
        line(verified ? "Paketsignatur · geprüft" : "Signatur der Metadaten · geprüft", 135, 273, 470);
        line(verified ? "SHA-256 · geprüft" : "SHA-256 · nach dem Download", 650, 273, 495);
        if (!finished) {
            const auto notes = updateNoteLines(offer.notes);
            const auto pages = std::max<std::size_t>(1, (notes.size() + UpdateNotesRows - 1) / UpdateNotesRows);
            const auto page = kind == UpdateDialog::Notes ? std::min(updateNotesPage_, pages - 1) : 0;
            ui_.label("Release Notes", 135, 313, 22, White, 460);
            if (pages > 1) line(std::to_string(page + 1) + " / " + std::to_string(pages), 650, 315, 180);
            const auto first = page * UpdateNotesRows;
            for (std::size_t i = first; i < std::min(first + UpdateNotesRows, notes.size()); ++i)
                line(std::string(notes[i]), 135, 344 + static_cast<int>(i - first) * 23, 1010, White, Graphics::Content::Verbatim);
            if (kind == UpdateDialog::Notes) {
                refButton({135, 566, 270, 50}, "Zurück", Action::ReleaseCheck, 0, 0, -1, 10);
                if (page) refButton({418, 566, 270, 50}, "Vorherige", Action::ReleaseCheck, 0, 1, -1, 16);
                if (page + 1 < pages) refButton({701, 566, 270, 50}, "Nächste", Action::ReleaseCheck, 0, 2, -1, 17);
                return;
            }
            drawUpdateProgress(135, 489, 1010);
        } else {
            ui_.label("Installation erfolgreich · 100 %", 135, 331, 22, White, 1010);
            track({135, 367, 1010, 10}, 1.0f);
            line("Nach dem Neustart wird die neue HOME-Version geladen.", 135, 390, 1010);
            if (!report->storage.backupDir.empty())
                line(ui_.localized("Sicherung · ") + report->storage.backupDir, 135, 424, 1010, Muted);
            if (updatesBusy_ || kind == UpdateDialog::Restart) drawUpdateProgress(135, 489, 1010);
        }
        if (updatesBusy_) return;
        switch (kind) {
            case UpdateDialog::Offer:
                refButton({135, 566, 220, 50}, "Später", Action::ReleaseCheck, 0, 0, -1, 10);
                refButton({370, 566, 275, 50}, "Änderungen anzeigen", Action::ReleaseCheck, 0, 1, -1, 11);
                refButton({660, 566, 485, 50}, "Update herunterladen & installieren", Action::ReleaseCheck, 0, 2, -1, 12);
                break;
            case UpdateDialog::Confirm:
                refButton({135, 566, 220, 50}, "Abbrechen", Action::ReleaseCheck, 0, 0, -1, 10);
                refButton({370, 566, 275, 50}, "Änderungen anzeigen", Action::ReleaseCheck, 0, 1, -1, 11);
                if (!updateRecovery_)
                    refButton({810, 566, 335, 50}, "Installation bestätigen", Action::ReleaseCheck, 0, 2, -1, 13);
                break;
            case UpdateDialog::Clean:
                refButton({135, 566, 270, 50}, "Nein", Action::ReleaseCheck, 0, 0, -1, 10);
                refButton({875, 566, 270, 50}, "Ja", Action::ReleaseCheck, 0, 1, -1, 14);
                break;
            case UpdateDialog::Restart:
                refButton({135, 566, 270, 50}, "Später", Action::ReleaseCheck, 0, 0, -1, 10);
                refButton({875, 566, 270, 50}, "Jetzt neu starten", Action::ReleaseCheck, 0, 1, -1, 15);
                break;
            case UpdateDialog::Notes: case UpdateDialog::SecurityError: break;
        }
    }

    void releaseCommand(int command) {
        if (updatesBusy_) return;
        if (overlay_ == Overlay::HomeUpdate && updateDialog_) {
            const auto kind = *updateDialog_;
            if (command == 10) updateBack();
            else if (command == 11 && (kind == UpdateDialog::Offer || kind == UpdateDialog::Confirm)) {
                updateNotesPage_ = 0;
                updateNotesReturn_ = kind;
                openUpdateDialog(UpdateDialog::Notes);
            } else if (command == 12 && kind == UpdateDialog::Offer) startUpdateWork(UpdateWork::Fetch);
            else if (command == 13 && kind == UpdateDialog::Confirm) startUpdateWork(UpdateWork::Install);
            else if (command == 14 && kind == UpdateDialog::Clean) startUpdateWork(UpdateWork::Erase);
            else if (command == 15 && kind == UpdateDialog::Restart) requestPower(native_home::PowerAction::Restart, "Neustart");
            else if (kind == UpdateDialog::Notes && command == 16 && updateNotesPage_) --updateNotesPage_;
            else if (kind == UpdateDialog::Notes && command == 17) ++updateNotesPage_;
            return;
        }
        if (page_ != Page::Design || settingsPane_ != UpdatesSettingsPane || overlay_ != Overlay::None) return;
        const auto recovery = home_update::currentBootRecovery().status;
        if (command == update_settings_controls::ConfirmBoot && home_update::canConfirmRecoveryBoot()) {
            if (home_update::confirmRecoveryBoot()) {
                updateRecovery_ = false;
                updateStatus_ = "HOME-Start bestätigt.";
            } else {
                updateRecovery_ = true;
                updateStatus_ = "HOME-Start konnte nicht bestätigt werden. microSD am PC prüfen.";
            }
            notice(updateStatus_);
            return;
        }
        const auto options = update_settings_controls::controls(home_update::OnlineInstallEnabled, updatesBusy_,
            updateRecovery_ || recovery == home_recovery::Status::Manual, recovery == home_recovery::Status::BootTrial,
            updateInstalled_.offer.has_value(), hasKnownGitHubUpdate());
        if (std::ranges::none_of(options, [command](const auto& option) {
            return option.enabled && option.command == command;
        })) return;

        if (command == update_settings_controls::Automatic) {
            preferences_.autoUpdate = !preferences_.autoUpdate;
            if (preferences_.autoUpdate) nextUpdateCheck_ = 0;
            else updateNotificationPending_ = false;
            savePreferences();
        } else if (command == update_settings_controls::CheckOnline) startUpdateWork(UpdateWork::Check);
        else if (command == update_settings_controls::CheckLocal) startUpdateWork(UpdateWork::Read);
        else if (command == update_settings_controls::InstallOnline) {
            if (hasFreshGitHubVersion() && updateOffer_.offer &&
                    updateOffer_.offer->target == lastGitHubVersion_) {
                openUpdateDialog(UpdateDialog::Offer);
                startUpdateWork(UpdateWork::Fetch);
            } else startUpdateWork(UpdateWork::Check);
        } else if (command == update_settings_controls::Restart) openUpdateDialog(UpdateDialog::Restart);
    }
