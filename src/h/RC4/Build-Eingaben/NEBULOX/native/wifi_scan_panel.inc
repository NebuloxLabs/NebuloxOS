    network_settings::WifiScan wifiScan_;
    std::vector<network_settings::AccessPoint> wifiAccessPoints_;
    std::vector<network_settings::WifiRow> wifiRows_;
    std::optional<Uint32> wifiScanStart_;
    Uint32 wifiScanPoll_ = 0;
    std::string wifiScanStatus_;

    void rebuildWifiRows() {
        wifiRows_ = network_settings::wifiRows(wifiProfiles_, wifiAccessPoints_);
        wifiProfilePage_ = std::clamp(wifiProfilePage_, 0, wifiLastProfilePage());
        controlCount_ = 0;
    }

    void stopWifiScan() {
        wifiScan_.stop();
        wifiScanStart_.reset();
    }

    void startWifiScan() {
        stopWifiScan();
        wifiAccessPoints_.clear();
        wifiScanStatus_.clear();
        reloadWifiProfiles();
        if (shieldMode_ == ShieldMode::Offline || shieldWriting()) {
            wifiScanStatus_ = "WLAN-Suche im Offline-Modus oder während der Hosts-Änderung gesperrt.";
            return;
        }
        if (network_settings::read().wifiEnabled == false) {
            wifiScanStatus_ = "Schalte WLAN ein, um nach Netzwerken zu suchen.";
            return;
        }
        const auto rc = wifiScan_.start();
        if (R_FAILED(rc)) {
            wifiScanStatus_ = "WLAN-Suche nicht verfügbar. Nintendo-Dialog öffnen.";
            native_home::logLifecycle("wifi-scan-start", "rc=0x%08X", rc);
            return;
        }
        wifiScanStatus_ = "Suche nach WLAN-Netzwerken …";
        wifiScanStart_ = wifiScanPoll_ = SDL_GetTicks();
    }

    void pollWifiScan() {
        if (!wifiScanStart_) return;
        if (overlay_ != Overlay::WifiProfiles || shieldMode_ == ShieldMode::Offline) {
            stopWifiScan();
            return;
        }
        const auto now = SDL_GetTicks();
        if (now - wifiScanPoll_ < 180) return;
        wifiScanPoll_ = now;
        bool complete = false;
        const auto rc = wifiScan_.poll(wifiAccessPoints_, complete);
        const bool expired = now - *wifiScanStart_ >= 15000;
        if (R_SUCCEEDED(rc) && !complete && !expired) return;

        stopWifiScan();
        const auto stats = wifiScan_.stats();
        if (complete) {
            wifiScanStatus_ = wifiAccessPoints_.empty() ?
                (stats.unnamed ? "Keine lesbaren Netznamen. WLAN einrichten · Nintendo." :
                    "Keine sichtbaren WLAN-Netzwerke. WLAN einrichten · Nintendo.") :
                std::to_string(wifiAccessPoints_.size()) + " sichtbare WLAN-Netzwerke gefunden.";
            reloadWifiProfiles();
        } else {
            wifiScanStatus_ = expired ? "WLAN-Suche abgelaufen. Erneut suchen oder Nintendo-Dialog öffnen." :
                "WLAN-Suche fehlgeschlagen. Nintendo-Dialog öffnen.";
        }
        native_home::logLifecycle("wifi-scan-result", "rc=0x%08X complete=%u timeout=%u records=%u unnamed=%u invalid=%u",
            rc, static_cast<unsigned>(complete), static_cast<unsigned>(!complete && expired),
            stats.records, stats.unnamed, stats.invalid);
    }

    void returnFromWifiSetup(const std::vector<network_settings::Profile>& before, bool compareProfiles) {
        wifiAccessPoints_.clear();
        wifiScanStatus_.clear();
        reloadWifiProfiles();
        if (compareProfiles && R_SUCCEEDED(wifiProfilesResult_))
            wifiSetupTarget_ = network_settings::newlySavedWifiProfile(before, wifiProfiles_);
        if (wifiSetupTarget_) {
            wifiProfileStatus_ = "WLAN-Profil gespeichert. Verbindung wird geprüft …";
            return;
        }
        startWifiScan();
        if (R_SUCCEEDED(wifiProfilesResult_) && wifiProfiles_.empty())
            wifiProfileStatus_ = "Im Nintendo-Dialog „Manuelle Einrichtung“ → „Speichern“ → „Zurück“ wählen.";
    }

    void selectWifiRow(int index) {
        if (overlay_ != Overlay::WifiProfiles || index < 0 || static_cast<size_t>(index) >= wifiRows_.size()) return;
        const auto profile = wifiRows_[static_cast<size_t>(index)].profile;
        if (profile) {
            stopWifiScan();
            wifiScanStatus_.clear();
            connectWifiProfile(static_cast<int>(*profile));
        } else openWifiSetup(); // NetConnect prompts for credentials and persists the profile.
    }

    void drawWifiRow(const network_settings::WifiRow& network, int row, int index) {
        const SDL_Rect box{204, 191 + row * 59, 872, 52};
        const bool focused = focus(row, 1);
        const auto color = focused ? Cyan : White;
        ui_.panel(box, focused, network.connected);
        mark(10, box.x + 17, box.y + 16, focused ? Cyan : InactiveIcon);
        ui_.label(network.name, box.x + 49, box.y + 13, 20, color, 474);
        ui_.label(network.connected ? "Verbunden" : network.profile ? "Gespeichert" : "Neu",
            box.x + 562, box.y + 15, 17, network.connected ? Cyan : Muted, 142);
        if (network.secured == true) {
            const int x = box.x + 733, y = box.y + 23;
            ui_.line(x + 2, y, x + 2, y - 5, Muted);
            ui_.line(x + 2, y - 5, x + 11, y - 5, Muted);
            ui_.line(x + 11, y - 5, x + 11, y, Muted);
            ui_.roundedRect({x, y, 14, 11}, Muted);
        }
        if (network.strength) {
            for (int bar = 0; bar < 3; ++bar) {
                const int height = 5 * (bar + 1);
                ui_.rect({box.x + 794 + bar * 8, box.y + 34 - height, 5, height},
                    bar < *network.strength ? color : InactiveIcon);
            }
        } else ui_.label("—", box.x + 794, box.y + 14, 17, Muted, 32);
        add(box, Action::WifiProfileSelect, row, 1, index);
    }
