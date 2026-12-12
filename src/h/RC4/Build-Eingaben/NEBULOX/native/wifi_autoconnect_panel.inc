    std::optional<Uint32> wifiAutoChecked_, wifiAutoAttempt_, wifiMissingSince_;
    std::optional<Uuid> wifiManualTarget_, wifiSetupTarget_;
    bool wifiAutoInspection_ = false;

    void wifiLifecycleChanged() {
        wifiAutoInspection_ = false;
        wifiAutoChecked_.reset();
        wifiAutoAttempt_.reset();
        wifiMissingSince_.reset();
        if (wifiConnectStart_) wifiConnectStart_ = wifiConnectPoll_ = SDL_GetTicks();
        metricsReady_ = networkSampleReady_ = false;
    }

    void stopWifiConnection() {
        wifiConnection_.stop();
        wifiConnectStart_.reset();
        wifiManualTarget_.reset();
        wifiSetupTarget_.reset();
        wifiLifecycleChanged();
    }

    bool wifiAutoBusy() const {
        return shieldMode_ == ShieldMode::Offline || shieldConfirm_ || queuedShieldAction_ || download_.busy() ||
            updatesBusy_ || transferWorker_.busy();
    }

    bool needsWifiRequest(const network_settings::State& network) const {
        using network_settings::Connection;
        return network.wifiEnabled == true && network.connection != Connection::Ethernet &&
            (network.ipv4.empty() || !network.ssid.empty()) &&
            (wifiSetupTarget_ || network.connection != Connection::Wifi || network.ipv4.empty());
    }

    void updateWifiConnection() {
        if (wifiConnectStart_) {
            pollWifiProfile();
            return;
        }
        const auto now = SDL_GetTicks();
        if (wifiAutoChecked_ && now - *wifiAutoChecked_ < 2500) return;
        wifiAutoChecked_ = now;
        if (wifiConnection_.active()) {
            bool connected = false;
            const auto rc = wifiConnection_.poll(connected);
            if (connected) {
                if (wifiMissingSince_) metricsReady_ = false;
                wifiMissingSince_.reset();
                return;
            }
            if (!wifiMissingSince_) {
                wifiMissingSince_ = now;
                metricsReady_ = false;
                logWifiResult("wifi-request-link-lost", rc, network_settings::read());
            }
            // Let NIFM recover an in-progress request before replacing it.
            if (wifiAutoBusy() || (R_SUCCEEDED(rc) && now - *wifiMissingSince_ < 8000)) return;
            wifiConnection_.stop();
            wifiMissingSince_.reset();
        }
        if (wifiAutoBusy() || shieldWorker_.busy() ||
            (wifiAutoAttempt_ && now - *wifiAutoAttempt_ < 15000)) return;
        if (!needsWifiRequest(network_settings::read())) return;
        wifiAutoAttempt_ = now;
        wifiAutoInspection_ = runShield(network_shield::Action::Inspect);
    }

    void finishWifiAutoInspection(bool inspected) {
        if (!wifiAutoInspection_) return;
        wifiAutoInspection_ = false;
        if (!inspected || wifiAutoBusy() || wifiConnection_.active()) return;
        if (!network_shield::loadedEmuPolicyMatches(shieldReport_)) {
            if (wifiSetupTarget_) wifiProfileStatus_ = "Profil gespeichert. Network Shield prüfen.";
            return;
        }

        const auto state = network_settings::read();
        if (!needsWifiRequest(state)) return;
        std::vector<network_settings::Profile> profiles;
        if (R_FAILED(network_settings::savedWifiProfiles(profiles))) return;
        auto target = wifiSetupTarget_;
        if (target && std::none_of(profiles.begin(), profiles.end(), [&](const network_settings::Profile& saved) {
                return std::memcmp(&saved.id, &*target, sizeof(Uuid)) == 0;
            })) {
            wifiSetupTarget_.reset();
            return;
        }
        if (!target) target = network_settings::automaticWifiProfile(profiles, preferences_.wifiProfile);
        if (!target) return;
        const auto rc = wifiConnection_.start(*target);
        logWifiResult("wifi-auto-submit", rc, state);
        if (R_SUCCEEDED(rc)) {
            wifiManualTarget_ = wifiSetupTarget_;
            wifiSetupTarget_.reset();
            wifiConnectStart_ = wifiConnectPoll_ = SDL_GetTicks();
        } else if (wifiSetupTarget_) {
            wifiProfileStatus_ = "Profil gespeichert. Verbindung konnte nicht starten.";
        }
    }

    void rememberWifiProfile(const Uuid& id) {
        const auto key = network_settings::wifiProfileKey(id);
        if (preferences_.wifiProfile == key) return;
        preferences_.wifiProfile = key;
        if (!premium::savePreferences(preferences_))
            notice("WLAN verbunden. Profil konnte nicht gespeichert werden.");
    }
