    enum class TransferView { Menu, Select, Peer, Receive, Inbox, Target, Confirm, History, Updates, Completed };
    static constexpr const char* TransferRestoreHint =
        "Zum Wiederherstellen brauchst du dasselbe Spiel mit exakt demselben Patchstand und einen angelegten Spielstand im Zielprofil.";
    enum class TransferButton {
        Open, Send, Receive, Backup, Inbox, History, Updates, Back, BeginReceive,
        Select, Page, Profile, Continue, Discover, Address, Peer, SendNow, Confirm, ApprovePeer, ShowUpdates, Finish
    };
    save_transfer::Worker transferWorker_;
    save_transfer::Action transferAction_ = save_transfer::Action::Scan;
    TransferView transferView_ = TransferView::Menu;
    bool transferBackup_ = false;
    int transferPage_ = 0;
    int transferProfile_ = -1;
    std::vector<std::size_t> transferSelected_;
    save_transfer::Reply transferState_;
    std::string transferMessage_;
    std::string transferAddress_;
    save_transfer::PairPhase transferPairPhase_ = save_transfer::PairPhase::Idle;
    std::optional<save_transfer::Inbox> transferIncoming_;
    std::optional<save_transfer::Slot> transferTarget_;
    save_transfer::Progress transferProgress_;
    bool transferCancelRequested_ = false;

    void transferNavigate(TransferView view) {
        transferView_ = view;
        transferPage_ = 0;
        row_ = column_ = 0;
        controlCount_ = 0;
    }

    const char* transferMode() const {
        switch (transferState_.mmc) {
            case save_transfer::Mmc::Sys: return "sysMMC";
            case save_transfer::Mmc::Emu: return "emuMMC";
            default: return "MMC unbestätigt";
        }
    }

    void transferJob(save_transfer::Request request) {
        if (transferWorker_.busy()) return;
        transferAction_ = request.action;
        transferProgress_ = {};
        transferCancelRequested_ = false;
        transferState_.completion = save_transfer::Completion::None;
        if (transferAction_ != save_transfer::Action::Scan) transferMessage_.clear();
        if (!transferWorker_.start(std::move(request))) transferMessage_ = "Aufgabe konnte nicht gestartet werden.";
        controlCount_ = 0;
    }

    void pollSaveTransfer() {
        auto done = transferWorker_.take();
        if (!done) {
            using save_transfer::Action;
            if (transferWorker_.busy() && (transferAction_ == Action::Send || transferAction_ == Action::Receive))
                transferProgress_.update(SDL_GetTicks64(), transferWorker_.bytes(), transferWorker_.total());
            const auto phase = transferWorker_.pairPhase();
            if (phase != transferPairPhase_) {
                transferPairPhase_ = phase;
                row_ = 0;
                column_ = phase == save_transfer::PairPhase::Confirm ? 1 : 0;
                controlCount_ = 0;
            }
            return;
        }
        transferPairPhase_ = save_transfer::PairPhase::Idle;
        using save_transfer::Action;
        transferState_.mmc = done->mmc;
        transferState_.completion = done->completion;
        transferMessage_ = std::move(done->message);
        if (transferAction_ == Action::Discover) {
            transferState_.peers = std::move(done->peers);
        } else {
            transferState_.inbox = std::move(done->inbox);
            transferState_.history = std::move(done->history);
            if (transferAction_ == Action::Scan) transferState_.slots = std::move(done->slots);
        }
        if (done->completion != save_transfer::Completion::None) {
            transferProgress_.update(SDL_GetTicks64(), transferWorker_.bytes(), transferWorker_.total());
            transferNavigate(TransferView::Completed);
        } else if (transferAction_ == Action::Import || transferAction_ == Action::Restore) {
            transferNavigate(TransferView::Inbox);
        }
        controlCount_ = 0;
    }

    void transferBack() {
        if (transferWorker_.busy()) {
            if (transferAction_ != save_transfer::Action::Import && transferAction_ != save_transfer::Action::Restore) {
                transferCancelRequested_ = true;
                transferWorker_.cancel();
            }
            return;
        }
        transferMessage_.clear();
        switch (transferView_) {
            case TransferView::Peer: transferNavigate(TransferView::Select); break;
            case TransferView::Target: transferNavigate(TransferView::Inbox); break;
            case TransferView::Confirm: transferNavigate(TransferView::Target); break;
            case TransferView::Completed:
                transferSelected_.clear();
                transferAddress_.clear();
                transferNavigate(TransferView::Menu);
                break;
            case TransferView::Menu: closeOverlay(); break;
            default: transferNavigate(TransferView::Menu); break;
        }
    }

    void transferMenuChoice(TransferButton button, bool open) {
        if (open) {
            if (managementBusyForTransfer()) return;
            transferMessage_.clear();
            transferSelected_.clear();
            transferProfile_ = -1;
            transferState_ = {};
            transferAddress_.clear();
            transferTarget_.reset();
            transferIncoming_.reset();
            showGlassDialog(Overlay::SaveTransfer);
        }
        if (button == TransferButton::Open) transferNavigate(TransferView::Menu);
        if (button == TransferButton::Send || button == TransferButton::Backup) {
            transferBackup_ = button == TransferButton::Backup;
            transferSelected_.clear();
            transferProfile_ = -1;
            transferNavigate(TransferView::Select);
        }
        if (button == TransferButton::Receive) transferNavigate(TransferView::Receive);
        if (button == TransferButton::Inbox) transferNavigate(TransferView::Inbox);
        if (button == TransferButton::History) transferNavigate(TransferView::History);
        if (button == TransferButton::Updates) transferNavigate(TransferView::Updates);
        if (open && button != TransferButton::Updates)
            transferJob({save_transfer::Action::Scan});
    }

    bool managementBusyForTransfer() const {
        return transferWorker_.busy() || worker_.busy() || moduleInstaller_.busy() || removalBusy_ || gameDataBusy_;
    }

    std::string transferKeyboard(const char* guide, std::size_t max, bool pairingCode = false) {
        SwkbdConfig config{};
        if (R_FAILED(swkbdCreate(&config, 0))) {
            transferMessage_ = "Tastatur nicht verfügbar.";
            return {};
        }
        swkbdConfigMakePresetDefault(&config);
        swkbdConfigSetGuideText(&config, ui_.localized(guide).c_str());
        swkbdConfigSetStringLenMax(&config, static_cast<u32>(max));
        if (pairingCode) {
            swkbdConfigSetType(&config, SwkbdType_QWERTY);
            swkbdConfigSetTextDrawType(&config, SwkbdTextDrawType_Line);
            swkbdConfigSetHeaderText(&config, ui_.localized("Kopplungscode · 20 Zeichen").c_str());
            swkbdConfigSetSubText(&config, ui_.localized("Groß- oder Kleinbuchstaben. Leerzeichen und Bindestriche sind optional.").c_str());
        }
        char text[96]{};
        const auto rc = swkbdShow(&config, text, sizeof(text));
        swkbdClose(&config);
        std::string value = R_SUCCEEDED(rc) ? text : "";
        // The caller owns the resulting temporary and never stores it in UI state.
        volatile char* raw = text;
        for (std::size_t i = 0; i < sizeof(text); ++i) raw[i] = 0;
        return value;
    }

    std::vector<std::size_t> transferProfiles() const {
        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < transferState_.slots.size(); ++i) {
            const auto& slot = transferState_.slots[i];
            if (std::ranges::none_of(result, [&](std::size_t index) {
                    const auto& entry = transferState_.slots[index];
                    return slot.key.userLow == entry.key.userLow && slot.key.userHigh == entry.key.userHigh;
                })) result.push_back(i);
        }
        return result;
    }

    std::vector<save_transfer::Slot> chosenTransfers() const {
        std::vector<save_transfer::Slot> result;
        for (const auto index : transferSelected_)
            if (index < transferState_.slots.size()) result.push_back(transferState_.slots[index]);
        return result;
    }

    void executeTransfer(TransferButton button, int parameter) {
        if (overlay_ != Overlay::SaveTransfer) {
            if (page_ == Page::Design && settingsPane_ == DataManagementSettingsPane && button <= TransferButton::Updates)
                transferMenuChoice(button, true);
            return;
        }
        if (button == TransferButton::Back) { transferBack(); return; }
        if (transferView_ == TransferView::Completed) {
            if (button == TransferButton::Finish) transferBack();
            return;
        }
        if (button == TransferButton::ApprovePeer) { transferWorker_.confirmPeer(); return; }
        if (transferWorker_.busy()) return;
        if (button <= TransferButton::Updates) { transferMenuChoice(button, false); return; }
        using save_transfer::Action;
        switch (button) {
            case TransferButton::BeginReceive:
                if (shieldMode_ == ShieldMode::Offline) transferMessage_ = "Aktiviere Local Only im Network Shield.";
                else transferJob({Action::Receive});
                break;
            case TransferButton::Select:
                if (parameter < 0) break;
                if (transferView_ == TransferView::Inbox && static_cast<std::size_t>(parameter) < transferState_.inbox.size()) {
                    transferIncoming_ = transferState_.inbox[parameter];
                    transferNavigate(TransferView::Target);
                } else if (static_cast<std::size_t>(parameter) < transferState_.slots.size()) {
                    if (transferView_ == TransferView::Target) {
                        transferTarget_ = transferState_.slots[parameter];
                        transferNavigate(TransferView::Confirm);
                    } else if (transferView_ == TransferView::Select) {
                        const auto index = static_cast<std::size_t>(parameter);
                        const auto selected = std::ranges::find(transferSelected_, index);
                        if (selected != transferSelected_.end()) transferSelected_.erase(selected);
                        else if (transferSelected_.size() < save_transfer::MaxBatchFiles) transferSelected_.push_back(index);
                        else transferMessage_ = "Maximal 16 Spielstände pro Transfer.";
                    }
                }
                break;
            case TransferButton::Page:
                transferPage_ = std::max(0, transferPage_ + parameter);
                controlCount_ = 0;
                break;
            case TransferButton::Profile: {
                const auto profiles = transferProfiles();
                ++transferProfile_;
                if (transferProfile_ >= static_cast<int>(profiles.size())) transferProfile_ = -1;
                transferPage_ = 0;
                break;
            }
            case TransferButton::Continue:
                if (transferSelected_.empty()) break;
                if (native_home::suspendedTitle()) { transferMessage_ = "Beende zuerst das laufende Spiel."; break; }
                if (transferBackup_) transferJob({Action::Backup, chosenTransfers()});
                else {
                    transferNavigate(TransferView::Peer);
                    if (shieldMode_ == ShieldMode::Offline) transferMessage_ = "Aktiviere Local Only im Network Shield.";
                    else transferJob({Action::Discover});
                }
                break;
            case TransferButton::Discover:
                if (shieldMode_ == ShieldMode::Offline) transferMessage_ = "Aktiviere Local Only im Network Shield.";
                else transferJob({Action::Discover});
                break;
            case TransferButton::Address: {
                auto address = transferKeyboard("IPv4-Adresse der Empfangskonsole", 15);
                if (!address.empty()) transferAddress_ = std::move(address);
                break;
            }
            case TransferButton::Peer:
                if (parameter >= 0 && static_cast<std::size_t>(parameter) < transferState_.peers.size())
                    transferAddress_ = transferState_.peers[parameter];
                break;
            case TransferButton::SendNow: {
                if (transferView_ != TransferView::Peer || transferAddress_.empty() || transferSelected_.empty()) break;
                if (native_home::suspendedTitle()) { transferMessage_ = "Beende zuerst das laufende Spiel."; break; }
                if (shieldMode_ == ShieldMode::Offline) {
                    transferMessage_ = "Aktiviere Local Only im Network Shield.";
                    break;
                }
                auto code = transferKeyboard("Kopplungscode der Empfangskonsole eingeben",
                                             save_transfer::PairCodeMaxLength, true);
                save_transfer::PairKey temporary{};
                const bool validCode = save_transfer::decodePairCode(code, temporary);
                volatile std::uint8_t* bytes = temporary.data();
                for (std::size_t i = 0; i < temporary.size(); ++i) bytes[i] = 0;
                if (validCode) transferJob({Action::Send, chosenTransfers(), {}, transferAddress_, std::move(code)});
                else if (!code.empty()) {
                    const bool hasDots = code.find('.') != std::string::npos || code.find("…") != std::string::npos;
                    volatile char* raw = code.data();
                    for (std::size_t i = 0; i < code.size(); ++i) raw[i] = 0;
                    transferMessage_ = hasDots
                        ? "Der vollständige Code hat 20 Zeichen ohne Punkte. Vergleiche ihn mit der Anzeige am Empfänger."
                        : "Gib alle 20 Codezeichen ein. Leerzeichen und Bindestriche sind optional.";
                }
                break;
            }
            case TransferButton::ShowUpdates:
                closeOverlay();
                show(Page::Storage);
                storageFilter_ = storage_center::Filter::Updates;
                storageBrowse();
                storageRefresh();
                break;
            case TransferButton::Confirm:
                if (!transferIncoming_ || !transferTarget_) break;
                if (native_home::suspendedTitle()) { transferMessage_ = "Beende zuerst das laufende Spiel."; break; }
                transferJob({transferIncoming_->bound ? Action::Restore : Action::Import, {*transferTarget_}, *transferIncoming_});
                break;
            default: break;
        }
    }

    void transferButton(SDL_Rect box, const char* title, TransferButton button, int row, int column, int parameter = 0) {
        refButton(box, title, Action::SaveTransfer, row, column, -1, transferParameter(button, parameter));
    }

    static int transferParameter(TransferButton button, int parameter) {
        return static_cast<int>(button) * 4096 + parameter + 1;
    }

    void dataManagementView(int x) {
        transferButton({x, 155, 798, 63}, "Speicherdaten übertragen", TransferButton::Open, 1, 1);
        transferButton({x, 235, 389, 60}, "Speicherdaten senden", TransferButton::Send, 2, 1);
        transferButton({x + 407, 235, 391, 60}, "Speicherdaten empfangen", TransferButton::Receive, 2, 2);
        transferButton({x, 312, 389, 60}, "Speicherdaten sichern", TransferButton::Backup, 3, 1);
        transferButton({x + 407, 312, 391, 60}, "Speicherdaten wiederherstellen", TransferButton::Inbox, 3, 2);
        transferButton({x, 389, 798, 60}, "Transferverlauf", TransferButton::History, 4, 1);
        transferButton({x, 466, 798, 60}, "Spiele-Updates", TransferButton::Updates, 5, 1);
    }

    void transferEntry(int visible, std::uint64_t id, const std::string& detail, std::size_t index,
                       bool selected = false) {
        const SDL_Rect item{120, 225 + visible * 59, 1040, 53};
        const int row = visible + 2;
        const bool active = focus(row, 1);
        ui_.panel(item, active, selected);
        const int gameIndex = library_->indexOf(id);
        const auto* game = gameIndex < 0 ? nullptr : library_->cached(gameIndex);
        if (game && game->cover) ui_.roundedImage(game->cover, {item.x + 8, item.y + 5, 43, 43}, 7);
        ui_.label(game ? game->name : transferTitleId(id), item.x + 66, item.y + 4,
                  22, active || selected ? Cyan : White, 941, Graphics::Content::Verbatim);
        ui_.label(detail, item.x + 66, item.y + 30, 16, Muted, 941, Graphics::Content::Verbatim);
        add(item, Action::SaveTransfer, row, 1, transferParameter(TransferButton::Select, static_cast<int>(index)));
    }

    std::string transferTitleId(std::uint64_t id) const {
        char text[17]{};
        std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(id));
        return text;
    }

    void transferList() {
        const bool inbox = transferView_ == TransferView::Inbox;
        const bool target = transferView_ == TransferView::Target;
        const auto profiles = transferProfiles();
        const auto* profile = transferProfile_ >= 0 && transferProfile_ < static_cast<int>(profiles.size())
            ? &transferState_.slots[profiles[transferProfile_]] : nullptr;
        if (!inbox && !target)
            transferButton({120, 166, 330, 45}, profile ? profile->profile.c_str() : "Alle Profile",
                           TransferButton::Profile, 1, 1);
        std::vector<std::size_t> visible;
        for (std::size_t i = 0; i < (inbox ? transferState_.inbox.size() : transferState_.slots.size()); ++i) {
            if (!inbox) {
                const auto& slot = transferState_.slots[i];
                if (target && transferIncoming_) {
                    if (transferIncoming_->item.application != slot.application) continue;
                    const auto& bound = transferIncoming_->bound;
                    if (!save_transfer::permittedSlot(bound ? &*bound : nullptr, slot.key)) continue;
                } else if (!target && profile &&
                           (slot.key.userLow != profile->key.userLow || slot.key.userHigh != profile->key.userHigh)) continue;
            }
            visible.push_back(i);
        }
        if (visible.empty()) {
            ui_.label(inbox ? "Keine geprüften Archive vorhanden." : target ? "Kein passender lokaler Spielstand vorhanden."
                      : "Keine zugänglichen Benutzer-Spielstände.", 122, 251, 22, Muted, 1018);
            if (target) ui_.wrappedLabel(TransferRestoreHint, {122, 293, 1018, 104}, 22, Muted);
            return;
        }
        constexpr int PerPage = 5;
        const auto begin = std::min(transferPage_ * PerPage, static_cast<int>(visible.size()) - 1);
        const auto end = std::min(begin + PerPage, static_cast<int>(visible.size()));
        std::array<int, PerPage> covers{};
        for (int i = begin; i < end; ++i) {
            const auto id = inbox ? transferState_.inbox[visible[i]].item.application : transferState_.slots[visible[i]].application;
            covers[i - begin] = library_->indexOf(id);
        }
        library_->updateVisible(std::span(covers).first(end - begin));
        for (int i = begin; i < end; ++i) {
            const auto index = visible[i];
            if (inbox) {
                const auto& item = transferState_.inbox[index];
                const auto type = item.bound ? "Lokales Backup" : "Empfangener Transfer";
                transferEntry(i - begin, item.item.application, ui_.localized(type) + " · v" +
                              std::to_string(item.item.version) + " · " + std::to_string(item.item.bytes / 1024) + " KiB", index);
            } else {
                const auto& slot = transferState_.slots[index];
                const auto detail = slot.reservedBytes
                    ? slot.profile + " · " + ui_.localized("Reserviert") + " " + std::to_string(slot.reservedBytes / 1024) + " KiB"
                    : slot.profile;
                transferEntry(i - begin, slot.application, detail, index,
                    std::ranges::find(transferSelected_, index) != transferSelected_.end());
            }
        }
        if (transferPage_ > 0) transferButton({380, 579, 166, 48}, "Vorherige", TransferButton::Page, 8, 2, -1);
        if (end < static_cast<int>(visible.size()))
            transferButton({555, 579, 168, 48}, "Nächste", TransferButton::Page, 8, 3, 1);
    }

    void transferProgressCard(int y, bool successful, bool showRate) {
        const auto& progress = transferProgress_;
        const SDL_Color green{102, 235, 169, 255};
        const auto accent = successful ? green : Cyan;
        ui_.panel({120, y, 1040, 144});
        ui_.label(std::to_string(progress.percent()) + " %", 142, y + 15, 26, accent, 115,
                  Graphics::Content::Verbatim);
        const auto total = progress.total ? std::to_string(progress.total) : "–";
        const auto bytes = std::to_string(progress.bytes) + " / " + total + " " + ui_.localized("Byte");
        ui_.label(bytes, 275, y + 19, 22, White, 854, Graphics::Content::Verbatim);
        const SDL_Rect lane{142, y + 63, 996, 14};
        if (successful) ui_.roundedRect(lane, green, 7);
        else track(lane, showRate ? progress.fill : static_cast<float>(progress.percent()) / 100.0f);
        if (showRate) {
            const auto rate = progress.bytesPerSecond && !progress.payloadComplete()
                ? std::to_string(*progress.bytesPerSecond) + " " + ui_.localized("Byte/s") : "–";
            const auto seconds = progress.secondsLeft();
            const auto eta = seconds ? std::to_string(*seconds) + " s" : "–";
            ui_.label(ui_.localized("Geschwindigkeit") + " · " + rate, 142, y + 98, 18, Muted, 488,
                      Graphics::Content::Verbatim);
            ui_.label(ui_.localized("Geschätzte Restzeit") + " · " + eta, 652, y + 98, 18, Muted, 486,
                      Graphics::Content::Verbatim);
        }
    }

    void transferDialog() {
        using save_transfer::Action;
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 188});
        ui_.panel({91, 63, 1098, 588});
        const char* heading = "Speicherdaten übertragen";
        switch (transferView_) {
            case TransferView::Select: heading = transferBackup_ ? "Speicherdaten sichern" : "Speicherdaten senden"; break;
            case TransferView::Receive: heading = "Speicherdaten empfangen"; break;
            case TransferView::Inbox: case TransferView::Target: case TransferView::Confirm:
                heading = "Speicherdaten wiederherstellen"; break;
            case TransferView::History: heading = "Transferverlauf"; break;
            case TransferView::Updates: heading = "Spiele-Updates"; break;
            default: break;
        }
        ui_.label(heading, 120, 85, 34, White, 873);
        ui_.label(transferMode(), 1000, 101, 18, Muted, 155);
        ui_.line(120, 139, 1159, 139, paletteDivider());
        if (transferView_ == TransferView::Completed) {
            using save_transfer::Completion;
            const auto result = transferState_.completion;
            const bool successful = result == Completion::Stored || result == Completion::Confirmed;
            const SDL_Color green{102, 235, 169, 255};
            ui_.label(successful ? "Übertragung erfolgreich" : "Empfang nicht bestätigt",
                      120, 173, 34, successful ? green : White, 1040);
            transferProgressCard(245, successful, false);
            if (successful) {
                ui_.label("SHA-256-Prüfsummen bestätigt", 120, 416, 22, green, 1040);
                ui_.label(result == Completion::Stored ? "Im Posteingang dieser Switch gespeichert." :
                          "Im Posteingang der Empfänger-Switch gespeichert.", 120, 456, 22, White, 1040);
            } else {
                ui_.wrappedLabel("Prüfe zuerst den Posteingang der Empfänger-Switch, bevor du erneut sendest.",
                                 {120, 413, 1040, 86}, 22, White);
            }
            transferButton({860, 579, 300, 48}, "Fertig", TransferButton::Finish, 0, 0);
            return;
        }
        if (transferWorker_.busy()) {
            using save_transfer::PairPhase;
            const auto phase = transferPairPhase_;
            if (phase == PairPhase::Confirm || phase == PairPhase::Wait) {
                const auto peer = transferWorker_.pairingPeer();
                ui_.label("Sicher gekoppelt", 120, 190, 26, Cyan, 990);
                ui_.label(peer, 120, 231, 26, White, 1000, Graphics::Content::Verbatim);
                if (phase == PairPhase::Confirm) {
                    ui_.wrappedLabel("Vergleiche die Adresse und bestätige den Transfer auf beiden Konsolen.",
                                     {120, 280, 1040, 75}, 22, White);
                    transferButton({743, 579, 417, 48},
                                   transferAction_ == Action::Send ? "Senden bestätigen" : "Empfang bestätigen",
                                   TransferButton::ApprovePeer, 0, 1);
                }
            } else if (const auto* ticket = transferWorker_.ticket()) {
                ui_.label("Kopplungscode · 20 Zeichen", 120, 190, 22, Muted, 990);
                constexpr int codeCellWidth = 44;
                ui_.panel({120, 226, 24 + save_transfer::PairSymbols * codeCellWidth, 51});
                for (std::size_t i = 0; i < ticket->code.size(); ++i) {
                    ui_.centered(std::string(1, ticket->code[i]),
                                 {132 + static_cast<int>(i) * codeCellWidth, 226, codeCellWidth, 51},
                                 26, Cyan, Graphics::Content::Verbatim);
                }
                ui_.label(ticket->address, 120, 293, 26, White, 1000, Graphics::Content::Verbatim);
                ui_.label("Code ist drei Minuten gültig.", 120, 339, 18, Muted, 1000);
            } else if (transferAction_ == Action::Send) {
                ui_.label(transferAddress_, 120, 193, 26, White, 1000, Graphics::Content::Verbatim);
            }
            const bool tracking = phase == PairPhase::Accepted;
            if (tracking) transferProgressCard(276, false, true);
            const bool importing = transferAction_ == Action::Import || transferAction_ == Action::Restore;
            const char* status = "Aufgabe läuft …";
            if (transferCancelRequested_) status = "Abbruch läuft …";
            else if (importing) status = "Sicherung und Wiederherstellung laufen …";
            else if (transferProgress_.payloadComplete())
                status = transferAction_ == Action::Send ? "Warte auf Prüfsummen- und Empfangsbestätigung …" :
                         "Prüfsummen und Speicherung werden geprüft …";
            else if (transferProgress_.total) status = "Übertragung läuft …";
            else if (phase == PairPhase::Accepted) status = "Übertragung wird vorbereitet …";
            else if (phase == PairPhase::Wait) status = "Warte auf Bestätigung der anderen Switch.";
            else if (phase == PairPhase::Confirm) status = "Bestätigung auf beiden Konsolen erforderlich.";
            else if (transferAction_ == Action::Receive) status = "Warte auf Sender …";
            else if (transferAction_ == Action::Send) status = "Kopplung läuft …";
            ui_.label(status, 120, 475, 22, White, 990);
            if (!importing) transferButton({120, 579, 230, 48}, "Abbrechen", TransferButton::Back, 0, 0);
            return;
        }
        if (!transferMessage_.empty())
            ui_.wrappedLabel(transferMessage_, {120, 526, 1040, 48}, 18, Cyan);
        transferButton({120, 579, 230, 48}, "Zurück", TransferButton::Back, 8, 0);
        switch (transferView_) {
            case TransferView::Completed: break;
            case TransferView::Menu:
                transferButton({120, 168, 510, 56}, "Speicherdaten senden", TransferButton::Send, 1, 1);
                transferButton({650, 168, 510, 56}, "Speicherdaten empfangen", TransferButton::Receive, 1, 2);
                transferButton({120, 242, 510, 56}, "Speicherdaten sichern", TransferButton::Backup, 2, 1);
                transferButton({650, 242, 510, 56}, "Speicherdaten wiederherstellen", TransferButton::Inbox, 2, 2);
                transferButton({120, 316, 510, 56}, "Transferverlauf", TransferButton::History, 3, 1);
                transferButton({650, 316, 510, 56}, "Spiele-Updates", TransferButton::Updates, 3, 2);
                break;
            case TransferView::Select:
                transferList();
                if (!transferSelected_.empty())
                    transferButton({830, 579, 330, 48}, transferBackup_ ? "Backup erstellen" : "Weiter", TransferButton::Continue, 8, 4);
                break;
            case TransferView::Receive:
                ui_.label("Empfang auf microSD", 120, 180, 22, Cyan, 1040);
                ui_.wrappedLabel("Beide Switches brauchen dasselbe lokale Netzwerk und denselben MMC-Typ (emuMMC oder sysMMC). Für den Empfang auf microSD muss das Spiel auf der Ziel-Switch nicht installiert sein.",
                                 {120, 213, 1040, 95}, 22, White);
                ui_.label("Wiederherstellen ins Zielprofil", 120, 324, 22, Cyan, 1040);
                ui_.wrappedLabel(TransferRestoreHint, {120, 357, 1040, 85}, 22, White);
                if (transferState_.mmc != save_transfer::Mmc::Unknown)
                    transferButton({743, 579, 417, 48}, "Empfang starten", TransferButton::BeginReceive, 8, 1);
                break;
            case TransferView::Peer:
                transferButton({120, 166, 510, 48}, "Konsolen suchen", TransferButton::Discover, 1, 1);
                transferButton({650, 166, 510, 48}, "IP manuell eingeben", TransferButton::Address, 1, 2);
                for (std::size_t i = 0; i < std::min<std::size_t>(transferState_.peers.size(), 8); ++i) {
                    const auto& peer = transferState_.peers[i];
                    transferButton({120 + static_cast<int>(i % 2) * 530, 228 + static_cast<int>(i / 2) * 54, 510, 46},
                                   peer.c_str(), TransferButton::Peer, 2 + i / 2, 1 + i % 2, i);
                }
                if (!transferAddress_.empty()) {
                    ui_.label(transferAddress_, 120, 467, 26, Cyan, 510, Graphics::Content::Verbatim);
                    transferButton({743, 579, 417, 48}, "Code eingeben", TransferButton::SendNow, 8, 1);
                }
                break;
            case TransferView::Inbox: case TransferView::Target: transferList(); break;
            case TransferView::Confirm:
                if (transferTarget_ && transferIncoming_) {
                    const auto id = transferTarget_->application;
                    const int gameIndex = library_->indexOf(id);
                    const auto* game = gameIndex < 0 ? nullptr : library_->cached(gameIndex);
                    ui_.label(game ? game->name : transferTitleId(id), 120, 176, 26, White, 1040, Graphics::Content::Verbatim);
                    ui_.label(transferTarget_->profile, 120, 229, 22, Cyan, 1040, Graphics::Content::Verbatim);
                    ui_.wrappedLabel(TransferRestoreHint, {120, 283, 1040, 94}, 22, White);
                    ui_.wrappedLabel("Der bestehende Spielstand des gewählten Profils wird nach einer verifizierten Sicherheitskopie ersetzt.",
                                     {120, 397, 1040, 94}, 22, Muted);
                    transferButton({743, 579, 417, 48}, "Ersetzen bestätigen", TransferButton::Confirm, 8, 1);
                }
                break;
            case TransferView::History:
                if (transferState_.history.empty()) ui_.label("Noch keine Transfers vorhanden.", 120, 195, 22, Muted, 1039);
                for (std::size_t i = 0; i < std::min<std::size_t>(transferState_.history.size(), 8); ++i)
                    ui_.label(transferState_.history[i], 120, 169 + 42 * i, 18, White, 1039, Graphics::Content::Verbatim);
                break;
            case TransferView::Updates:
                ui_.wrappedLabel("Für den lokalen Versionsabgleich öffne auf beiden Konsolen im Nintendo-HOME die Softwareoptionen (+), dann Software-Update und Version an lokale Nutzer angleichen.",
                                 {120, 179, 1040, 195}, 22, White);
                transferButton({743, 579, 417, 48}, "Spiele-Updates anzeigen", TransferButton::ShowUpdates, 8, 1);
                break;
        }
    }
