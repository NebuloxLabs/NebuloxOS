    enum class ShieldMode { Default, Local, Offline };
    ShieldMode shieldMode_ = ShieldMode::Default;
    int shieldDnsPage_ = 0;
    bool shieldOpening_ = false;
    std::string shieldDnsNotice_;

    enum class ShieldWake { Idle, Inspect, Retest, Testing };
    ShieldWake shieldWake_ = ShieldWake::Idle;
    Uint32 shieldWakeStarted_ = 0, shieldWakeLastProbe_ = 0;
    bool shieldWakeJob_ = false;
    network_shield::ResumeContext shieldBeforeWake_, shieldPassedContext_;
    bool shieldActiveAfterWake_ = false;
    network_shield::ResumeMatch shieldResumeMatch_ = network_shield::ResumeMatch::Unknown;
    std::optional<network_shield::ResumeContext> shieldResumeConsent_;

    bool shieldWriting() const {
        return shieldWorker_.busy() && (shieldAction_ == network_shield::Action::ApplyPolicy ||
            shieldAction_ == network_shield::Action::RevertPolicy);
    }

    struct OnlineRequest {
        Page page;
        Overlay overlay;
        int pane, selected;
        std::uint64_t report;
        std::function<void()> resume;
        bool quiet;
    };
    std::optional<OnlineRequest> shieldOnlineRequest_;
    bool shieldDispatching_ = false, shieldInternetPaused_ = false;

    std::uint64_t shieldNetworkGeneration_ = 0;
    std::optional<network_shield::HttpsEvidence> shieldHttpsEvidence_;
    std::optional<network_shield::HttpsScope> supportHttpsScope_;
    bool shieldLocalWifi_ = false;

    network_shield::HttpsScope shieldHttpsScope() const {
        return {shieldReport_.profile.key, shieldReport_.config.fingerprint, shieldNetworkGeneration_};
    }

    void noteShieldHttps(const network_shield::HttpsScope& scope, bool confirmed) {
        if (scope != shieldHttpsScope() || scope.network.empty() || scope.rules.empty()) return;
        if (confirmed) shieldHttpsEvidence_ = network_shield::HttpsEvidence{scope, SDL_GetTicks64()};
        else shieldHttpsEvidence_.reset();
    }

    void resetShieldHttps() {
        ++shieldNetworkGeneration_;
        shieldLocalWifi_ = false;
        shieldHttpsEvidence_.reset();
    }

    void onlineNotice(const char* message) {
        if (overlay_ == Overlay::ModManager) modNotice_ = message;
        notice(message);
    }

    bool onlineAllowed(std::function<void()> resume, bool quiet = false) {
        if (shieldMode_ != ShieldMode::Default || shieldInternetPaused_) {
            if (!quiet) onlineNotice("NEBULØX-Internet ist in Network Shield gesperrt.");
            return false;
        }
        if (shieldDispatching_) return true;
        if (updatesBusy_ || (shieldWorker_.busy() && shieldAction_ != network_shield::Action::Inspect)) {
            if (!quiet) onlineNotice("Netzwerkprüfung läuft. Bitte erneut versuchen.");
            return false;
        }
        if (!shieldOnlineRequest_) {
            if (!shieldWorker_.busy() && !runShield(network_shield::Action::Inspect)) {
                if (!quiet) onlineNotice("Netzwerkprüfung konnte nicht gestartet werden.");
                return false;
            }
            shieldOnlineRequest_ = OnlineRequest{
                page_, overlay_, settingsPane_, selected_, reportRequest_, std::move(resume), quiet};
        }
        if (!quiet) onlineNotice("Network Shield prüft die geladenen DNS-Regeln …");
        return false;
    }

    void finishOnlineCheck(bool inspected) {
        if (!shieldOnlineRequest_) return;
        auto request = std::move(*shieldOnlineRequest_);
        shieldOnlineRequest_.reset();
        if (request.page != page_ || request.overlay != overlay_ || request.pane != settingsPane_ ||
            request.selected != selected_ || request.report != reportRequest_) return;
        if (!inspected || shieldMode_ != ShieldMode::Default || shieldInternetPaused_) {
            if (!request.quiet) onlineNotice("Netzwerk geändert. Starte den Onlineabruf erneut.");
            return;
        }
        const auto& profile = shieldReport_.profile;
        const bool matchingWifiRequest = profile.link == network_shield::Link::Local &&
            profile.profileId && wifiConnection_.matchesActive(*profile.profileId, profile.ipv4);
        const auto verdict = network_shield::internetVerdict(shieldReport_, matchingWifiRequest);
        if (verdict == network_shield::InternetVerdict::NoConnection) {
            if (!request.quiet) onlineNotice("Kein aktives WLAN oder LAN für den Onlineabruf.");
            return;
        }
        if (verdict != network_shield::InternetVerdict::Ready) {
            if (!request.quiet) onlineNotice("Network Shield: Nintendo-DNS-Regeln nicht bestätigt. Schutz unter Einstellungen → Netzwerk prüfen.");
            return;
        }
        if (overlay_ == Overlay::ModManager) modNotice_.clear();
        shieldDispatching_ = true;
        request.resume();
        shieldDispatching_ = false;
    }

    void invalidateShield() {
        resetShieldHttps();
        shieldOnlineRequest_.reset();
        shieldResumeMatch_ = network_shield::ResumeMatch::Unknown;
        shieldActiveAfterWake_ = false;
        shieldReport_.checked = 0;
        shieldReport_.dnsTick = 0;
        shieldReport_.legacy = {};
        shieldReport_.cares = {};
        shieldInvalidated_ = shieldWorker_.busy();
        shieldWorker_.cancel();
    }

    bool runShield(network_shield::Action action, bool wakeJob = false) {
        using ShieldAction = network_shield::Action;
        if (shieldWorker_.busy()) {
            if (shieldAction_ == network_shield::Action::Inspect && action != shieldAction_) queuedShieldAction_ = action;
            return false;
        }
        if (action != ShieldAction::Inspect &&
            (worker_.busy() || download_.busy() || transferWorker_.busy() || updatesBusy_)) {
            shieldReport_.notice = "Eine andere NEBULØX-Aufgabe läuft. Bitte danach erneut versuchen.";
            if (action == ShieldAction::NativeTest || action == ShieldAction::Export)
                shieldDnsNotice_ = shieldReport_.notice;
            return false;
        }
        shieldAction_ = action;
        shieldInvalidated_ = false;
        if (action == ShieldAction::NativeTest) shieldReport_.dnsTick = 0;
        if (action == ShieldAction::Test || action == ShieldAction::Disconnect || action == ShieldAction::ApplyPolicy ||
            action == ShieldAction::RevertPolicy)
            invalidateShield();
        if (!shieldWorker_.start(action, shieldReport_, wakeJob && action == ShieldAction::NativeTest)) {
            if (action == ShieldAction::Inspect) {
                shieldOpening_ = false;
                shieldReport_.dnsTick = 0;
            }
            shieldReport_.notice = "Prüfung konnte nicht gestartet werden.";
            if (action == ShieldAction::NativeTest || action == ShieldAction::Export)
                shieldDnsNotice_ = shieldReport_.notice;
            return false;
        }
        shieldWakeJob_ = wakeJob;
        if (!wakeJob && action == ShieldAction::NativeTest) shieldWake_ = ShieldWake::Idle;
        return true;
    }

    void shieldAwoke() {
        wifiLifecycleChanged();
        shieldBeforeWake_ = network_shield::resumeContext(shieldReport_);
        invalidateShield();
        queuedShieldAction_.reset();
        shieldWakeJob_ = false;
        shieldWake_ = ShieldWake::Inspect;
        shieldWakeStarted_ = shieldWakeLastProbe_ = SDL_GetTicks();
        shieldReport_.notice = "Netzwerk und DNS-Konfiguration werden geprüft.";
    }

    void finishShieldWake(network_shield::Action action) {
        using namespace network_shield;
        if (action == network_shield::Action::NativeTest) {
            shieldWake_ = ShieldWake::Idle;
            const auto legacy = counts(shieldReport_.dns.answers[0]);
            const auto cares = counts(shieldReport_.dns.answers[1]);
            if (currentDns(shieldReport_) &&
                (legacy.blocked != DnsNames.size() || cares.blocked != DnsNames.size())) {
                shieldReport_.notice = legacy.unblocked || cares.unblocked ?
                    "DNS-Test nach Standby meldet freigegebene Abfragen." : "DNS-Test nach Standby unvollständig.";
                shieldDnsNotice_ = shieldReport_.notice;
            }
            return;
        }

        const auto context = resumeContext(shieldReport_);
        if (!context.connected && SDL_GetTicks() - shieldWakeStarted_ < 8000) return;
        shieldWake_ = ShieldWake::Idle;
        shieldResumeMatch_ = compareResume(shieldBeforeWake_, context);
        switch (shieldResumeMatch_) {
            case ResumeMatch::Unknown:
                shieldReport_.notice = "Netz oder Schutzkonfiguration nach Standby unbestätigt.";
                break;
            case ResumeMatch::NetworkChanged:
                shieldReport_.notice = "Netzwerk seit dem Standby geändert. Schutz erneut prüfen.";
                break;
            case ResumeMatch::ConfigurationChanged:
                shieldReport_.notice = "DNS-Konfiguration seit dem Standby geändert. Schutz erneut prüfen.";
                break;
            case ResumeMatch::Same:
                shieldActiveAfterWake_ = mayRetainActivation(shieldPassedContext_, context);
                shieldReport_.notice = shieldActiveAfterWake_ ? std::string{} :
                    "DNS-Einstellungen unverändert. Eine neue Messung steht aus.";
                if (shieldResumeConsent_ && shieldMode_ == ShieldMode::Default &&
                    mayRetest(*shieldResumeConsent_, context)) shieldWake_ = ShieldWake::Retest;
                break;
        }
    }

    void pumpShieldWake() {
        using ShieldAction = network_shield::Action;
        if (shieldWorker_.busy() || shieldConfirm_) return;
        const auto now = SDL_GetTicks();
        if (shieldWake_ == ShieldWake::Inspect && now - shieldWakeLastProbe_ >= 1000) {
            shieldWakeLastProbe_ = now;
            if (!runShield(ShieldAction::Inspect, true)) {
                shieldWake_ = ShieldWake::Idle;
                shieldReport_.notice = "Netz oder Schutzkonfiguration nach Standby unbestätigt.";
            }
        }
        if (shieldWake_ == ShieldWake::Retest) {
            if (shieldMode_ != ShieldMode::Default || !shieldResumeConsent_ ||
                !network_shield::mayRetest(*shieldResumeConsent_, network_shield::resumeContext(shieldReport_))) {
                shieldWake_ = ShieldWake::Idle;
                return;
            }
            if ((worker_.busy() || download_.busy() || transferWorker_.busy()) && now - shieldWakeStarted_ < 12000) return;
            shieldWake_ = runShield(ShieldAction::NativeTest, true) ? ShieldWake::Testing : ShieldWake::Idle;
        }
    }

    std::pair<int, int> shieldConfirmFocus_{};
    bool shieldReturnToDnsCheck_ = false;

    void dismissShieldConfirm() {
        shieldConfirm_ = 0;
        row_ = shieldConfirmFocus_.first;
        column_ = shieldConfirmFocus_.second;
        navigation_.blockHeld();
        controlCount_ = 0;
    }

    void openShield() {
        if (!networkSettingsOpen()) return;
        showGlassDialog(Overlay::NetworkShield);
        shieldReport_.checked = 0;
        shieldReport_.legacy = {};
        shieldReport_.cares = {};
        shieldOpening_ = true;
        shieldView_ = 0;
        shieldDnsPage_ = 0;
        shieldDnsNotice_.clear();
        shieldConfirm_ = 0;
        shieldReturnToDnsCheck_ = false;
        row_ = column_ = 0;
        runShield(network_shield::Action::Inspect);
    }

    void pollShield() {
        network_shield::Report next;
        if (shieldWorker_.take(next)) {
            const bool wakeJob = shieldWakeJob_ && !shieldInvalidated_;
            shieldWakeJob_ = false;
            if (shieldInvalidated_) {
                next.checked = 0;
                next.dnsTick = 0;
                next.legacy = {};
                next.cares = {};
                next.notice = "Netzwerkzustand neu prüfen.";
            }
            if (next.changed || next.profile.key != shieldReport_.profile.key) {
                resetShieldHttps();
                shieldResumeMatch_ = network_shield::ResumeMatch::Unknown;
                shieldActiveAfterWake_ = false;
            }
            if (!shieldInvalidated_ && shieldAction_ == network_shield::Action::NativeTest) {
                shieldActiveAfterWake_ = false;
                shieldPassedContext_ = currentDns(next) && fullDnsPass(next.dns) ? resumeContext(next) :
                    network_shield::ResumeContext{};
            }
            if (next.notice.empty() && shieldAction_ == network_shield::Action::Inspect && !next.changed)
                next.notice = shieldReport_.notice;
            if (shieldAction_ == network_shield::Action::NativeTest || shieldAction_ == network_shield::Action::Export)
                shieldDnsNotice_ = next.notice == "DNS-Prüfung abgeschlossen." ? std::string{} : next.notice;
            else if (next.changed || next.profile.key != shieldReport_.profile.key)
                shieldDnsNotice_.clear();
            const auto& profile = next.profile;
            shieldLocalWifi_ = !shieldInvalidated_ && overlay_ == Overlay::NetworkShield &&
                profile.link == network_shield::Link::Local && profile.profileId &&
                wifiConnection_.matchesActive(*profile.profileId, profile.ipv4);
            shieldReport_ = std::move(next);
            if (shieldAction_ == network_shield::Action::NativeTest &&
                std::exchange(shieldReturnToDnsCheck_, false) && overlay_ == Overlay::NetworkShield &&
                shieldView_ == 1 && !shieldConfirm_ && focus(2, 0)) column_ = 1;
            shieldRefreshed_ = SDL_GetTicks();
            if (shieldAction_ == network_shield::Action::Inspect) {
                finishOnlineCheck(!shieldInvalidated_);
                finishWifiAutoInspection(!shieldInvalidated_);
            }
            if (wakeJob) finishShieldWake(shieldAction_);
            else if (shieldWake_ == ShieldWake::Testing) shieldWake_ = ShieldWake::Idle;
            if (overlay_ == Overlay::NetworkShield && shieldOpening_) {
                if (shieldAction_ == network_shield::Action::Inspect) shieldOpening_ = false;
                else runShield(network_shield::Action::Inspect);
            }
        }
        if (overlay_ == Overlay::NetworkShield && queuedShieldAction_ && !shieldWorker_.busy()) {
            const auto action = *queuedShieldAction_;
            queuedShieldAction_.reset();
            runShield(action);
        }
        pumpShieldWake();
        if (overlay_ == Overlay::NetworkShield && shieldWake_ == ShieldWake::Idle && !shieldWorker_.busy() &&
            !shieldConfirm_ && SDL_GetTicks() - shieldRefreshed_ >= 4000) runShield(network_shield::Action::Inspect);
    }

    void shieldCommand(int command) {
        using ShieldAction = network_shield::Action;
        if (command == 0) { dismissShieldConfirm(); return; }
        const int request = shieldConfirm_;
        if (command == 5) {
            dismissShieldConfirm();
            if ((request == 3 || request == 8) &&
                (worker_.busy() || download_.busy() || updatesBusy_ || transferWorker_.busy())) {
                shieldReport_.notice = "Eine andere NEBULØX-Aufgabe läuft. Bitte danach erneut versuchen.";
                return;
            }
            if (request == 1) runShield(ShieldAction::Test);
            if (request == 2) runShield(ShieldAction::Restore);
            if (request == 3) {
                shieldMode_ = ShieldMode::Offline;
                stopWifiConnection();
                runShield(ShieldAction::Disconnect);
            }
            if (request == 6) runShield(ShieldAction::ApplyPolicy);
            if (request == 7) runShield(ShieldAction::RevertPolicy);
            if (request == 10) {
                shieldView_ = 1;
                shieldDnsPage_ = 0;
                runShield(ShieldAction::NativeTest);
                shieldReturnToDnsCheck_ = shieldWorker_.busy() &&
                    (shieldAction_ == ShieldAction::NativeTest || queuedShieldAction_ == ShieldAction::NativeTest);
                row_ = 2;
                column_ = shieldReturnToDnsCheck_ ? 0 : 1;
            }
            if (request == 11) {
                if (shieldWriting()) return;
                const auto result = network_settings::setWifiEnabled(true);
                if (R_FAILED(result)) {
                    showActionFailure("WLAN einschalten", result);
                } else {
                    shieldMode_ = ShieldMode::Default;
                    invalidateShield();
                    wifiLifecycleChanged();
                    shieldReport_.notice = "Offline-Modus beendet. WLAN ist eingeschaltet.";
                }
            }
            if (request == 12) requestPower(native_home::PowerAction::Restart, "Neustart");
            if (request == 13) {
                const auto context = network_shield::resumeContext(shieldReport_);
                if (shieldMode_ == ShieldMode::Default && context.eligible) {
                    shieldResumeConsent_ = context;
                    shieldReport_.notice = "Auto-DNS ist für dieses Netz bis zum Ende der HOME-Sitzung erlaubt.";
                } else {
                    shieldReport_.notice = "Auto-DNS braucht ein bestätigtes Netz und eine bestätigte emuMMC-Konfiguration.";
                }
            }
            if (request == 8 || request == 9) {
                shieldMode_ = request == 8 ? ShieldMode::Local : ShieldMode::Default;
                invalidateShield();
                shieldReport_.notice = request == 8 ?
                    "Local Only gewählt. Internet-Uplink und IPv6-Routing extern trennen." :
                    "Modus beendet. NEBULØX prüft die DNS-Regeln beim nächsten Onlineabruf.";
            }
            return;
        }
        if (command == 10 && shieldMode_ != ShieldMode::Default) {
            shieldReport_.notice = "Für die Online-DNS-Prüfung zunächst Offline oder Local Only verlassen.";
            shieldDnsNotice_ = shieldReport_.notice;
            return;
        }
        if ((command == 6 || command == 7) && (shieldWorker_.busy() || shieldReport_.config.policyTarget.empty())) {
            shieldReport_.notice = "Zur Änderung muss die konfigurierte emuMMC-ID eindeutig sein.";
            return;
        }
        if (command == 4) {
            shieldOnlineRequest_.reset();
            resetShieldHttps();
            shieldInternetPaused_ = !shieldInternetPaused_;
            shieldReport_.notice = shieldInternetPaused_ ? "NEBULØX-Internet pausiert." :
                "NEBULØX prüft die DNS-Regeln beim nächsten Onlineabruf.";
            return;
        }
        if (command == 13 && shieldResumeConsent_) {
            shieldResumeConsent_.reset();
            shieldReport_.notice = "Auto-DNS nach Standby ist aus.";
            return;
        }
        shieldConfirmFocus_ = {row_, column_};
        shieldConfirm_ = command;
        navigation_.blockHeld();
        row_ = column_ = 0;
        controlCount_ = 0;
    }

    void shieldDnsDialog() {
        using namespace network_shield;
        constexpr int perPage = 6;
        const bool live = shieldWorker_.busy() && shieldAction_ == network_shield::Action::NativeTest;
        const auto scan = live ? shieldWorker_.progress() : shieldReport_.dns;
        const auto legacy = counts(scan.answers[0]), cares = counts(scan.answers[1]);
        const auto date = verifiedTime(scan.epoch);
        const bool current = !shieldOpening_ && currentDns(shieldReport_);
        const bool hasResults = live || current || !date.empty();
        const char* heading = live ? "DNS-Prüfung läuft" : current ? "Aktuelle DNS-Messung" :
            !date.empty() ? "Frühere DNS-Messung" : "Noch keine DNS-Messung";
        ui_.panel({102, 203, 1074, 92});
        ui_.label(heading, 116, 213, 22, current || live ? Cyan : White, 720);
        if (!live && !date.empty())
            ui_.centered(date, {906, 208, 250, 30}, 18, Muted, Graphics::Content::Verbatim);
        if (hasResults) {
            const auto totals = [&](const char* resolver, const DnsCounts& result, int x) {
                ui_.label(std::string(resolver) + " · " + std::to_string(result.blocked) + "/" +
                          std::to_string(DnsNames.size()) + " " + ui_.localized("blockiert"), x, 241, 18, White, 510);
                ui_.label(ui_.localized("Freigegeben") + " " + std::to_string(result.unblocked), x, 266, 18, White, 239);
                ui_.label(ui_.localized("Ungeprüft") + " " + std::to_string(result.unknown), x + 248, 266, 18, White, 263);
            };
            totals("Legacy DNS", legacy, 116);
            totals("c-ares DNS", cares, 651);
        }
        if (live) {
            const auto total = DnsNames.size() * 2;
            const auto done = std::min<std::size_t>(shieldWorker_.completedQueries(), total);
            ui_.centered(std::to_string(done) + " / " + std::to_string(total), {906, 208, 250, 30}, 18, Cyan);
            ui_.rect({104, 290, 1070, 3}, {83, 119, 136, 110});
            if (done) ui_.rect({104, 290, static_cast<int>(1070 * done / total), 3}, Cyan);
        }
        ui_.label("Domain", 116, 306, 18, Cyan, 470);
        ui_.label("Legacy DNS", 657, 306, 18, Cyan, 230);
        ui_.label("c-ares DNS", 920, 306, 18, Cyan, 230);
        const auto color = [](DnsFinding finding) {
            return finding == DnsFinding::Blocked ? SDL_Color{106, 235, 171, 255} :
                finding == DnsFinding::Unblocked ? SDL_Color{255, 130, 137, 255} : SDL_Color{245, 199, 111, 255};
        };
        for (int row = 0; row < perPage; ++row) {
            const auto i = static_cast<size_t>(shieldDnsPage_ * perPage + row);
            if (i >= DnsNames.size()) break;
            const int y = 330 + 32 * row;
            ui_.panel({102, y, 1074, 29});
            const std::string_view domain = DnsNames[i];
            const auto copies = std::count(DnsNames.begin(), DnsNames.end(), domain);
            std::string label(domain);
            if (copies > 1) {
                const auto ordinal = 1 + std::count(DnsNames.begin(), DnsNames.begin() + i, domain);
                label += "  ·  " + std::to_string(ordinal) + "/" + std::to_string(copies);
            }
            ui_.label(label, 116, y + 4, 18, White, 522, Graphics::Content::Verbatim);
            for (size_t lane = 0; lane < 2; ++lane) {
                const auto result = scan.answers[lane][i];
                constexpr const char* labels[]{
                    "Ungeprüft", "Blockiert", "Freigegeben", "Nicht aufgelöst",
                    "Zeitüberschreitung", "Offline", "Fehler", "Nicht unterstützt"
                };
                ui_.label(labels[static_cast<unsigned>(result)], lane ? 920 : 657, y + 4, 18,
                          color(result), 230);
            }
        }
        ui_.label(std::to_string(1 + shieldDnsPage_ * perPage) + "–" +
                  std::to_string(std::min((shieldDnsPage_ + 1) * perPage, static_cast<int>(DnsNames.size()))) +
                  " / 35", 104, 538, 18, Muted, 240);
        if (!live && !shieldDnsNotice_.empty())
            ui_.label(shieldDnsNotice_, 271, 538, 18, Muted, 905);
        else if (!live && !hasResults)
            ui_.label("Schutz prüfen, um die Ergebnisse zu sehen.", 271, 538, 18, Muted, 905);
        if (hosversionGet() != 0 && !hosversionAtLeast(23, 0, 0))
            ui_.label("Die asynchrone DNS-Prüfung benötigt Systemversion 23.0.0 oder neuer.", 271, 557, 18, Muted, 905);
        refButton({102, 581, 184, 50}, live ? "Abbrechen" : "Zurück",
                  live ? Action::ShieldOperation : Action::ShieldView, 2, 0, -1, live ? 5 : 0);
        if (!live)
            refButton({300, 581, 205, 50}, scan.epoch ? "Erneut prüfen" : "Schutz prüfen", Action::ShieldRestore, 2, 1, -1, 10);
        if (shieldDnsPage_)
            refButton({520, 581, 164, 50}, "Vorherige", Action::ShieldOperation, 2, 2, -1, 3);
        if (shieldDnsPage_ < (static_cast<int>(DnsNames.size()) - 1) / perPage)
            refButton({699, 581, 162, 50}, "Nächste", Action::ShieldOperation, 2, 3, -1, 4);
        if (!live && scan.epoch)
            refButton({875, 581, 300, 50}, "Bericht exportieren", Action::ShieldOperation, 2, 4, -1, 2);
    }

    void shieldDialog() {
        using namespace network_shield;
        using ShieldAction = network_shield::Action;
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 220});
        ui_.panel({72, 55, 1136, 610});
        ui_.label("Network Shield 2.0", 102, 80, 34, White, 1040);
        ui_.line(102, 134, 1177, 134, paletteDivider());
        if (shieldConfirm_) {
            constexpr const char* prompts[] = {
                "",
                "DNS-Test nur im isolierten Testnetz ohne Internet-Uplink starten. Es werden ausschließlich drei reservierte .test-Namen abgefragt.",
                "Eine geprüfte Wiederherstellungskopie im NEBULØX-Ordner ablegen?",
                "WLAN deaktivieren? Für vollständige Trennung muss ein vorhandenes LAN-Kabel ebenfalls abgezogen sein.",
                "",
                "",
                "Nintendo-DNS-Regeln für diese emuMMC einrichten? Vorhandene Zeilen werden gesichert. Neue Sperrregeln haben innerhalb der betroffenen Domains Vorrang. WLAN ausschalten, LAN abziehen und danach vollständig neu starten.",
                "Gesicherten Hosts-Zustand dieser emuMMC zurückspielen? Bei einer zwischenzeitlich extern geänderten Datei wird abgebrochen. WLAN ausschalten, LAN abziehen und danach vollständig neu starten.",
                "Local Only wählen? Lokaler Transfer bleibt verfügbar. NEBULØX sperrt Internetabrufe. Das Testnetz braucht extern getrennten Internet-Uplink und IPv6-Routing.",
                "Offline beziehungsweise Local Only verlassen? WLAN bleibt in seinem aktuellen Zustand.",
                "35 DNS-Namen mit beiden Resolvern prüfen? Die Anfragen können den konfigurierten DNS-Resolver erreichen. Die Prüfung öffnet keine Verbindung zu den zurückgegebenen Adressen.",
                "Offline-Modus verlassen und WLAN einschalten? Andere Dienste können sich anschließend wieder mit Netzwerken verbinden.",
                "Jetzt vollständig neu starten, damit Atmosphère die Hosts-Regeln einliest?",
                "DNS nach Standby automatisch prüfen? Das gilt in dieser HOME-Sitzung im selben bestätigten Netz mit unveränderter emuMMC-Konfiguration. Die Anfragen können den eingestellten DNS-Resolver erreichen."
            };
            ui_.wrappedLabel(prompts[shieldConfirm_], {102, 172, 1040, 130}, 22, White);
            if (shieldConfirm_ == 6 || shieldConfirm_ == 7)
                ui_.label("Ziel · atmosphere/hosts/" + shieldReport_.config.policyTarget, 102, 327, 18, Cyan, 1040);
            refButton({102, 582, 260, 50}, "Abbrechen", Action::ShieldRestore, 0, 0, -1, 0);
            refButton({790, 582, 386, 50}, "Bestätigen", Action::ShieldRestore, 0, 1, -1, 5);
            return;
        }
        const auto& state = shieldReport_;
        constexpr const char* views[]{"Übersicht", "DNS-Prüfung", "Diagnose", "Konfiguration", "Ereignisse"};
        for (int i = 0; i < 5; ++i)
            refButton({102 + i * 216, 149, 210, 43}, views[i], Action::ShieldView, 0, i, -1, i, i == shieldView_);
        if (shieldView_ == 1) { shieldDnsDialog(); return; }
        const auto row = [&](const std::string& value, int y, SDL_Color color = White) {
            ui_.label(value, 102, y, 18, color, 1074);
        };
        const auto known = [](const std::string& value) { return value.empty() ? std::string("Unbekannt") : value; };
        const auto summary = [](const Resolver& result, bool measured) {
            if (!measured) return std::string("Keine aktuelle Messung");
            return std::to_string(result.blocked) + " umgeleitet / " + std::to_string(result.resolved) +
                " ohne Umleitung / " + std::to_string(result.unknown) + " unklar · Kontrolle " +
                (result.control == Answer::Control ? "OK" : result.control == Answer::Blocked ? "umgeleitet" : "unbestätigt");
        };
        const bool measured = state.checked && armTicksToNs(armGetSystemTick() - state.checked) < 600'000'000'000ULL;
        if (shieldView_ == 0) {
            const auto legacy = counts(state.dns.answers[0]);
            const auto cares = counts(state.dns.answers[1]);
            const bool current = !shieldOpening_ && currentDns(state);
            const auto result = overview(state.config.status, shieldOpening_ || shieldWriting() ||
                                         shieldWake_ != ShieldWake::Idle,
                                         state.config.policyRecovery || state.config.policyOutdated, current, legacy, cares,
                                         shieldActiveAfterWake_);
            const char* title = "DNS-Schutz nicht bestätigt";
            const char* detail = "Schutz prüfen oder für emuMMC einrichten.";
            SDL_Color statusColor = White;
            switch (result) {
                case Overview::Reading:
                    title = "DNS-Schutz wird geprüft";
                    detail = "";
                    break;
                case Overview::Active:
                    title = "DNS-Schutz aktiv";
                    detail = current ? "DNS-Schutzprüfung bestanden" : "Geladene DNS-Regeln nach Standby bestätigt.";
                    if (current) statusColor = {106, 235, 171, 255};
                    else {
                        title = "DNS-Regeln nach Standby bestätigt";
                        detail = "Eine neue DNS-Messung steht aus.";
                    }
                    break;
                case Overview::Configured:
                    title = "DNS-Schutz konfiguriert";
                    detail = current ? "Prüfung unvollständig" : "Prüfung steht aus";
                    break;
                case Overview::Inactive:
                    title = "DNS-Schutz nicht aktiv";
                    detail = current && (legacy.unblocked || cares.unblocked) ?
                        "Die Prüfung meldet freigegebene DNS-Abfragen." :
                        "Schutz einrichten oder Konfiguration prüfen.";
                    statusColor = {255, 130, 137, 255};
                    break;
                case Overview::Restart:
                    title = "DNS-Schutz: Neustart erforderlich";
                    detail = "Nach dem Neustart den Schutz prüfen.";
                    break;
                case Overview::Unconfirmed:
                    if (current) detail = "Prüfung unvollständig";
                    else if (shieldResumeMatch_ == ResumeMatch::Same && !state.config.policyRecovery &&
                             !state.config.policyOutdated) {
                        title = "DNS-Einstellungen unverändert";
                        detail = "Prüfung steht aus";
                    }
                    break;
            }
            ui_.panel({102, 205, 1074, 83});
            ui_.rect({104, 222, 3, 49}, statusColor);
            ui_.label(title, 122, 216, 34, statusColor, 545);
            if (*detail) ui_.label(detail, 122, 260, 18, Muted, 545);

            const auto& net = state.profile;
            const bool fresh = result != Overview::Reading && !shieldInvalidated_ &&
                               SDL_GetTicks() - shieldRefreshed_ < 8000;
            const bool wifi = fresh && (net.link == Link::Wifi || shieldLocalWifi_);
            const bool internet = fresh && net.hasGateway && (wifi || net.link == Link::Lan) &&
                loadedEmuPolicyMatches(state) && shieldHttpsEvidence_ &&
                shieldHttpsEvidence_->current(shieldHttpsScope(), SDL_GetTicks64());
            const bool restricted = shieldMode_ != ShieldMode::Default || shieldInternetPaused_;
            const bool dnsBlocked = fresh && current && fullDnsPass(state.dns);
            const auto statusLine = [&](const char* title, const char* value, SDL_Rect bounds) {
                ui_.label(ui_.localized(title) + " · " + ui_.localized(value), bounds.x, bounds.y, 18, White, bounds.w);
            };
            statusLine("WLAN", wifi ? "Verbunden" : fresh && net.wifiKnown && !net.wifiEnabled ? "Aus" :
                       "Unbestätigt", {680, 216, 202, 25});
            statusLine("Internet", restricted ? "Gesperrt" : internet ? "Verfügbar (HTTPS)" : "Unbestätigt",
                       {891, 216, 274, 25});
            statusLine("Nintendo-Dienste (DNS)", dnsBlocked ? "Blockiert" : "Unbestätigt",
                       {680, 252, 485, 25});

            const bool showEarlierPass = state.lastPassedDns.epoch > 0 && (!current || !fullDnsPass(state.dns));
            const auto& shown = showEarlierPass ? state.lastPassedDns : state.dns;
            const bool showingCurrent = current && !showEarlierPass;
            const auto date = verifiedTime(shown.epoch);
            ui_.panel({102, 301, 1074, 119});
            ui_.label(showingCurrent ? "Aktuelle DNS-Messung" : showEarlierPass ? "Letzte erfolgreiche DNS-Messung" :
                      date.empty() ? "Noch keine DNS-Messung" : "Frühere DNS-Messung",
                      120, 310, 18, showingCurrent ? Cyan : Muted, 706);
            if (!date.empty())
                ui_.centered(date, {914, 304, 246, 31}, 18, Muted, Graphics::Content::Verbatim);
            if (showingCurrent || !date.empty()) {
                const auto visibleLegacy = counts(shown.answers[0]);
                const auto visibleCares = counts(shown.answers[1]);
                const auto total = "/" + std::to_string(DnsNames.size()) + " " + ui_.localized("blockiert");
                ui_.label("Legacy DNS · " + std::to_string(visibleLegacy.blocked) + total,
                          120, 343, 22, White, 499);
                ui_.label("c-ares DNS · " + std::to_string(visibleCares.blocked) + total,
                          650, 343, 22, White, 498);
                ui_.label(ui_.localized("Freigegeben") + " · " +
                          std::to_string(visibleLegacy.unblocked + visibleCares.unblocked) + "     " +
                          ui_.localized("Ungeprüft") + " · " +
                          std::to_string(visibleLegacy.unknown + visibleCares.unknown), 120, 384, 18, Muted, 1029);
            } else {
                ui_.label("Schutz prüfen, um die Ergebnisse zu sehen.", 120, 349, 22, Muted, 1029);
            }
            row("DNS-Schutz ersetzt keine Firewall. Systemweite Isolation unbestätigt.", 430, Muted);
        } else if (shieldView_ == 2) {
            const char* mode = state.config.mmc == Mmc::Emu ? "emuMMC" : state.config.mmc == Mmc::Sys ? "sysMMC" : "MMC unbekannt";
            row("Firmware " + known(state.config.firmware) + " · Atmosphère " +
                known(state.config.atmosphere) + " · " + ui_.localized(mode), 215);
            const auto& net = state.profile;
            row(ui_.localized("WLAN") + " · " + ui_.localized(!net.wifiKnown ? "Unbekannt" : !net.wifiEnabled ? "Aus" :
                net.link == Link::Wifi ? "Verbunden" : "Ein") +
                "     LAN · " + ui_.localized(net.link == Link::Lan ? "Aktiver NIFM-Pfad" : "Nicht als aktiver Pfad bestätigt"), 244);
            row(ui_.localized("Lokale IPv4") + " · " + known(net.ipv4) + " · " +
                ui_.localized(net.hasGateway ? "Gateway gemeldet" : "Kein Gateway bestätigt") +
                "     " + ui_.localized("IPv6 · Schnittstellenadresse nicht ermittelt"), 273);
            row(ui_.localized("Aktiver IPv4-DNS") + " · " + known(net.dns) +
                (net.localDns ? " · " + ui_.localized("Im lokalen Subnetz") : ""), 302);
            row(net.ipv4.empty() ? "Lokales Netz · Keine bestätigte IPv4-Adresse" :
                "Lokales Netz · IPv4 zugewiesen. Erreichbarkeit eines Gegenübers unbestätigt.", 331);
            row(transferWorker_.busy() ? "Lokaler Transfer · Auftrag läuft" : "Lokaler Transfer · Kein aktiver Auftrag", 360);
            const auto last = verifiedTime(state.lastVerified);
            row(ui_.localized("Letzter verifizierter Labortest") + " · " + (last.empty() ? ui_.localized("Keiner gespeichert") : last), 389);
            row(ui_.localized("Labor Legacy") + " · " + summary(state.legacy, measured), 414);
            row(ui_.localized("Labor c-ares") + " · " + summary(state.cares, measured), 432);
        } else if (shieldView_ == 3) {
            row("Auf SD erwartet · " + known(state.config.expected), 215);
            row("Laut Atmosphère-Startlog · " + known(state.config.selected), 244);
            row("Sperrumleitungen für vier Nintendo-Stichproben laut Regeln · SD " +
                std::to_string(state.config.sdSamples) + "/4 · Startlog " + std::to_string(state.config.loggedSamples) + "/4", 273);
            row(state.config.matchingCanaries ? "Lokale Testregeln auf SD und im Startlog erkennbar" :
                "Lokale Testregeln fehlen oder weichen ab", 302);
            ui_.wrappedLabel(state.config.notice, {102, 332, 1074, 54}, 18, Muted);
            ui_.wrappedLabel(state.config.policyRecovery ? "Sicherungszustand prüfen und bei Bedarf zurückspielen." :
                state.config.policyLoaded ? "Atmosphère-Startlog bestätigt diese Shield-Regelgeneration." :
                state.config.policyInstalled ? "Schutzdatei gespeichert. Neustart erforderlich." :
                "DNS-Schutz kann für eine bestätigte emuMMC direkt eingerichtet werden.",
                             {102, 391, 1074, 50}, 18, Muted);
        } else {
            row("Letztes protokolliertes Ereignis", 215);
            ui_.wrappedLabel(state.events.empty() ? "Kein Ereignis verfügbar." : state.events, {102, 247, 1074, 112}, 18, Muted);
            row("Der Export enthält den aktuellen Bericht, die Ereignisse und die letzte Resolver-Spur.", 378);
        }
        auto message = state.notice;
        if (shieldView_ == 0 && message == "DNS-Prüfung abgeschlossen.") message.clear();
        const bool busy = shieldWorker_.busy();
        if (busy && shieldAction_ != ShieldAction::Inspect) {
            message = shieldAction_ == ShieldAction::Test ?
                "DNS-Test läuft · " + std::to_string(shieldWorker_.completedQueries()) + " / " +
                    std::to_string(Domains.size() * 2) + " Abfragen" : "Vorgang läuft …";
        }
        if (shieldView_ == 0 && message.empty()) {
            using network_shield::InternetVerdict;
            const auto route = internetVerdict(state, shieldLocalWifi_);
            if (shieldMode_ != ShieldMode::Default) message = "NEBULØX-Internet in diesem Modus gesperrt.";
            else if (shieldInternetPaused_) message = "NEBULØX-Internet pausiert.";
            else if (route == InternetVerdict::Ready &&
                     (!shieldHttpsEvidence_ || !shieldHttpsEvidence_->current(shieldHttpsScope(), SDL_GetTicks64())))
                message = "Ein erfolgreicher NEBULØX-Download oder eine Updateprüfung bestätigt HTTPS.";
        }
        ui_.wrappedLabel(message, {102, 457, 1074, 44}, 18, Muted);
        if (!busy || shieldAction_ == ShieldAction::Inspect) {
            const char* activation = state.config.policyInstalled ? "DNS-Schutz reparieren" : "DNS-Schutz aktivieren";
            const bool restart = state.config.status == Status::RestartRequired;
            if (shieldView_ == 0) {
                refButton({102, 508, 346, 48}, activation, Action::ShieldRestore, 1, 0, -1, 6);
                refButton({463, 508, 346, 48}, "Schutz prüfen", Action::ShieldRestore, 1, 1, -1, 10);
                refButton({824, 508, 352, 48}, "DNS-Ergebnisse anzeigen", Action::ShieldView, 1, 2, -1, 1);
                refButton({372, 582, 256, 50}, "Offline-Modus", Action::ShieldRestore, 2, 1, -1, 3);
                refButton({642, 582, 256, 50}, shieldMode_ == ShieldMode::Default ? "Local Only" : "Modus verlassen",
                          Action::ShieldRestore, 2, 2, -1, shieldMode_ == ShieldMode::Default ? 8 : 9);
                if (restart)
                    refButton({912, 582, 264, 50}, "Neustart", Action::ShieldRestore, 2, 3, -1, 12);
                else if (shieldMode_ == ShieldMode::Default)
                    refButton({912, 582, 264, 50}, shieldInternetPaused_ ? "Internet fortsetzen" : "Internet pausieren",
                              Action::ShieldRestore, 2, 3, -1, 4);
            } else if (shieldView_ == 3) {
                refButton({102, 508, 346, 48}, activation, Action::ShieldRestore, 1, 0, -1, 6);
                refButton({463, 508, 346, 48}, restart ? "Neustart" : "Schutz prüfen",
                          Action::ShieldRestore, 1, 1, -1, restart ? 12 : 10);
                refButton({824, 508, 352, 48}, "Hosts zurückspielen", Action::ShieldRestore, 1, 2, -1, 7);
                refButton({312, 582, 267, 50}, "Backup erstellen", Action::ShieldBackup, 2, 1);
                refButton({593, 582, 284, 50}, "Restore-Kopie erstellen", Action::ShieldRestore, 2, 2, -1, 2);
                refButton({891, 582, 285, 50}, "Testregeln vorbereiten", Action::ShieldOperation, 2, 3, -1, 0);
            } else {
                refButton({102, 508, 256, 48}, shieldView_ == 2 ? "Labortest starten" : "Schutz prüfen", Action::ShieldRestore, 1, 0, -1, shieldView_ == 2 ? 1 : 10);
                refButton({372, 508, 256, 48}, "Bericht exportieren", Action::ShieldOperation, 1, 1, -1, 2);
                refButton({642, 508, 256, 48}, "Offline-Modus", Action::ShieldRestore, 1, 2, -1, 3);
                refButton({912, 508, 264, 48}, shieldInternetPaused_ ? "Internet fortsetzen" : "Internet pausieren",
                          Action::ShieldRestore, 1, 3, -1, 4);
                refButton({372, 582, 256, 50}, "Local Only", Action::ShieldRestore, 2, 1, -1, 8);
                if (shieldMode_ != ShieldMode::Default)
                    refButton({642, 582, 256, 50}, "Modus verlassen", Action::ShieldRestore, 2, 2, -1, 9);
                if (shieldView_ == 2)
                    refButton({912, 582, 264, 50}, shieldResumeConsent_ ? "Auto-DNS · Ein" : "Auto-DNS · Aus",
                              Action::ShieldRestore, 2, 3, -1, 13);
            }
        }
        refButton({102, 582, shieldView_ == 3 ? 196 : 256, 50}, busy && shieldAction_ == ShieldAction::Test ? "Test abbrechen" : "Zurück",
                  Action::Cancel, 2, 0);
    }
