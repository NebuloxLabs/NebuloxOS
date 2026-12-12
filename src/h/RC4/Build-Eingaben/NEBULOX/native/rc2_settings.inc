    static bool sameSettingsUser(const AccountUid& left, const AccountUid& right) {
        return left.uid[0] == right.uid[0] && left.uid[1] == right.uid[1];
    }

    void refreshSettingsUsers() {
        AccountUid preferred{};
        if (settingsUser_ >= 0 && settingsUser_ < profileCount_) preferred = profiles_[settingsUser_].id;
        settingsUsersLoaded_ = loadProfiles(0);
        settingsUser_ = profileCount_ ? 0 : -1;
        for (int i = 0; i < profileCount_; ++i) {
            if (sameSettingsUser(profiles_[i].id, preferred)) {
                settingsUser_ = i;
                break;
            }
        }
        controlCount_ = 0;
    }

    void userSettingsView(int x) {
        if (!settingsUsersLoaded_) {
            ui_.label("Benutzerliste nicht verfügbar.", x, 165, 18, Muted, 760);
            refButton({x, 205, 365, 49}, "Erneut laden", Action::UserEditOpen, 1, 1);
            return;
        }
        if (!profileCount_) ui_.label("Keine lokalen Benutzer vorhanden.", x, 162, 18, Muted, 380);
        for (int i = 0; i < profileCount_; ++i) {
            const SDL_Rect item{x, 151 + 57 * i, 365, 51};
            const bool focused = focus(i + 1, 1);
            const bool selected = i == settingsUser_;
            const auto& user = profiles_[i];
            ui_.panel(item, focused, selected);
            if (selected) ui_.roundedRect({item.x + 5, item.y + 8, 4, item.h - 16}, Cyan);
            const SDL_Rect avatar{item.x + 15, item.y + 5, 41, 41};
            if (user.avatar) ui_.roundedImage(user.avatar.get(), avatar, 8);
            else ui_.roundedRect(avatar, Muted);
            ui_.wrappedLabel(user.name, {item.x + 66, item.y + 6, item.w - 77, item.h - 12},
                             18, selected ? Cyan : White, Graphics::Content::Verbatim);
            add(item, Action::UserEditSelect, i + 1, 1, i);
        }

        const int right = x + 399;
        if (settingsUser_ >= 0 && settingsUser_ < profileCount_) {
            const auto& user = profiles_[settingsUser_];
            const SDL_Rect avatar{right, 154, 108, 108};
            if (user.avatar) ui_.roundedImage(user.avatar.get(), avatar, 16);
            else ui_.label("Kein Profilbild verfügbar", avatar.x, avatar.y + 30, 18, Muted, 385);
            ui_.wrappedLabel(user.name, {right, 276, 390, 58}, 22, White, Graphics::Content::Verbatim);
            refButton({right, 347, 390, 50}, "Spitznamen ändern", Action::UserEditApplet, 3, 2, -1, 0);
            refButton({right, 408, 390, 50}, "Profilbild ändern", Action::UserEditApplet, 4, 2, -1, 1);
        }
        if (profileCount_ == ACC_USER_LIST_SIZE) {
            ui_.wrappedLabel("Maximale Benutzeranzahl erreicht.", {right, 481, 390, 52}, 18, Muted);
        } else {
            refButton({right, 469, 390, 50}, "Neuen Benutzer erstellen", Action::UserCreate, 5, 2);
        }
    }

    void openSettingsProfileEditor(bool icon) {
        if (settingsUser_ < 0 || settingsUser_ >= profileCount_) return;
        const auto uid = profiles_[settingsUser_].id;
        navigation_.blockHeld();
        const Result result = icon ? pselShowUserIconEditor(uid) : pselShowUserNicknameEditor(uid);
        navigation_.blockHeld();
        refreshSettingsUsers();
        if (R_FAILED(result)) {
            char message[96]{};
            std::snprintf(message, sizeof(message), "Nintendo-Editor beendet (0x%08X).", result);
            notice(message);
        }
    }

    void createSettingsUser() {
        auto result = accountInitialize(AccountServiceType_System);
        if (R_FAILED(result)) { notice("Kontodienst nicht verfügbar."); return; }
        std::array<AccountUid, ACC_USER_LIST_SIZE> previous{};
        s32 count = 0;
        result = accountListAllUsers(previous.data(), previous.size(), &count);
        if (R_FAILED(result) || count < 0 || count > ACC_USER_LIST_SIZE) {
            accountExit();
            notice("Benutzerliste konnte nicht geprüft werden.");
            return;
        }
        if (count == ACC_USER_LIST_SIZE) {
            accountExit();
            refreshSettingsUsers();
            notice("Maximale Benutzeranzahl erreicht.");
            return;
        }
        bool permitted = false;
        result = accountIsUserRegistrationRequestPermitted(&permitted);
        if (R_FAILED(result) || !permitted) {
            accountExit();
            char message[120]{};
            std::snprintf(message, sizeof(message),
                          "Nintendo-Benutzererstellung hier nicht verfügbar (0x%08X).", result);
            notice(message);
            return;
        }
        navigation_.blockHeld();
        result = pselShowUserCreator();
        accountExit();
        navigation_.blockHeld();
        refreshSettingsUsers();
        if (!settingsUsersLoaded_) { notice("Benutzerliste konnte nicht neu geladen werden."); return; }
        for (int i = 0; i < profileCount_; ++i) {
            const auto& uid = profiles_[i].id;
            if (std::none_of(previous.begin(), previous.begin() + count,
                             [&](const AccountUid& known) { return sameSettingsUser(uid, known); })) {
                settingsUser_ = i;
                row_ = i + 1;
                column_ = 1;
                notice("Neuer Benutzer erstellt.");
                return;
            }
        }
        if (R_FAILED(result)) {
            char message[105]{};
            std::snprintf(message, sizeof(message), "Nintendo-Dialog ohne neuen Benutzer (0x%08X).", result);
            notice(message);
        } else notice("Kein neuer Benutzer erstellt.");
    }

    static std::string zoneName(const TimeLocationName& zone) {
        return {zone.name, std::find(std::begin(zone.name), std::end(zone.name), '\0')};
    }

    static std::string dateTimeText(const TimeCalendarTime& time) {
        char text[32]{};
        std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u",
                      unsigned(time.year), unsigned(time.month), unsigned(time.day),
                      unsigned(time.hour), unsigned(time.minute));
        return text;
    }

    void dateTimeSettingsView(int x) {
        TimeCalendarTime local{};
        TimeCalendarAdditionalInfo additional{};
        TimeLocationName zone{};
        u64 timestamp{};
        const bool timeAvailable = R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &timestamp)) &&
            R_SUCCEEDED(timeToCalendarTimeWithMyRule(timestamp, &local, &additional));
        const bool zoneAvailable = R_SUCCEEDED(timeGetDeviceLocationName(&zone));
        infoLine("Lokale Systemzeit (24 Stunden)", timeAvailable ? dateTimeText(local) : "Nicht verfügbar", x, 153, 790);
        infoLine("Systemzeitzone", zoneAvailable ? zoneName(zone) : "Nicht verfügbar", x, 209, 790);
        ui_.wrappedLabel("RC2-Hardwaretest · Änderungen werden erst nach deiner Bestätigung an Horizon übergeben.",
                         {x, 276, 790, 53}, 18, Muted);
        if (pendingClock_ || pendingZone_) {
            ui_.wrappedLabel("Vorschau: " + pendingDateTimeLabel_, {x, 358, 790, 52}, 22, White);
            refButton({x, 430, 360, 53}, "Übernehmen", Action::DateTimeCommit, 2, 1);
            refButton({x + 383, 430, 325, 53}, "Abbrechen", Action::DateTimeCancel, 2, 2);
        } else {
            if (timeAvailable && zoneAvailable)
                refButton({x, 348, 360, 53}, "Datum & Uhrzeit einstellen", Action::DateTimeEdit, 1, 1, -1, 0);
            if (zoneAvailable)
                refButton({x + 383, 348, 325, 53}, "Zeitzone einstellen", Action::DateTimeEdit, 1, 2, -1, 1);
        }
        if (!dateTimeResult_.empty()) ui_.wrappedLabel(dateTimeResult_, {x, 512, 790, 91}, 19, White);
    }

    void cancelDateTimeEdit() {
        pendingClock_.reset();
        pendingZone_.reset();
        pendingDateTimeLabel_.clear();
    }

    void editDateTime(bool changeZone) {
        TimeLocationName zone{};
        if (R_FAILED(timeGetDeviceLocationName(&zone))) return;
        std::string initial = zoneName(zone);
        if (!changeZone) {
            TimeCalendarTime local{};
            TimeCalendarAdditionalInfo additional{};
            u64 now{};
            if (R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &now)) ||
                R_FAILED(timeToCalendarTimeWithMyRule(now, &local, &additional))) return;
            initial = dateTimeText(local);
        }

        SwkbdConfig keyboard{};
        if (R_FAILED(swkbdCreate(&keyboard, 0))) { notice("Tastatur nicht verfügbar."); return; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetHeaderText(&keyboard, changeZone ? "Horizon-Zeitzone, z. B. Europe/Berlin" : "JJJJ-MM-TT HH:MM (24 Stunden)");
        swkbdConfigSetInitialText(&keyboard, initial.c_str());
        swkbdConfigSetStringLenMax(&keyboard, changeZone ? sizeof(zone.name) - 1 : 16);
        char entered[sizeof(zone.name)]{};
        const Result keyboardResult = swkbdShow(&keyboard, entered, sizeof(entered));
        swkbdClose(&keyboard);
        navigation_.blockHeld();
        if (R_FAILED(keyboardResult)) return;
        const std::string_view text(entered);
        dateTimeResult_.clear();

        if (changeZone) {
            TimeLocationName next{};
            TimeZoneRule rule{};
            if (text.empty() || text.size() >= sizeof(next.name)) return;
            std::copy(text.begin(), text.end(), next.name);
            if (R_FAILED(timeLoadTimeZoneRule(&next, &rule))) {
                dateTimeResult_ = "Horizon kennt diese Zeitzone nicht oder stellt ihre Regel nicht bereit.";
                return;
            }
            pendingZone_ = next;
        } else {
            unsigned year{}, month{}, day{}, hour{}, minute{};
            if (text.size() != 16 ||
                std::sscanf(entered, "%4u-%2u-%2u %2u:%2u", &year, &month, &day, &hour, &minute) != 5 ||
                year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1 || day > 31 ||
                hour > 23 || minute > 59) {
                dateTimeResult_ = "Ungültiges Datum oder ungültige Uhrzeit. Verwende JJJJ-MM-TT HH:MM.";
                return;
            }
            const TimeCalendarTime date{u16(year), u8(month), u8(day), u8(hour), u8(minute), 0, 0};
            u64 values[2]{};
            s32 count{};
            TimeCalendarTime verified{};
            TimeCalendarAdditionalInfo verifiedInfo{};
            if (dateTimeText(date) != text || R_FAILED(timeToPosixTimeWithMyRule(&date, values, 2, &count)) ||
                count != 1 || R_FAILED(timeToCalendarTimeWithMyRule(values[0], &verified, &verifiedInfo)) ||
                dateTimeText(verified) != text) {
                dateTimeResult_ = "Diese Ortszeit ist ungültig oder mehrdeutig. Wähle eine eindeutige Ortszeit.";
                return;
            }
            pendingClock_ = values[0];
            pendingClockZone_ = zone;
        }
        pendingDateTimeLabel_ = text;
        row_ = 2;
        column_ = 2;
        controlCount_ = 0;
    }

    void commitDateTimeEdit() {
        if (!pendingClock_ && !pendingZone_) return;
        Result result{};
        Result readback{};
        bool matches = false;
        if (pendingZone_) {
            result = timeSetDeviceLocationName(&*pendingZone_);
            if (R_SUCCEEDED(result)) {
                TimeLocationName current{};
                readback = timeGetDeviceLocationName(&current);
                matches = R_SUCCEEDED(readback) && zoneName(current) == zoneName(*pendingZone_);
            }
        } else if (pendingClock_) {
            TimeLocationName currentZone{};
            if (R_FAILED(timeGetDeviceLocationName(&currentZone)) ||
                zoneName(currentZone) != zoneName(pendingClockZone_)) {
                dateTimeResult_ = "Die Zeitzone hat sich geändert. Bitte Datum und Uhrzeit erneut auswählen.";
                cancelDateTimeEdit();
                controlCount_ = 0;
                return;
            }
            result = timeSetCurrentTime(TimeType_UserSystemClock, *pendingClock_);
            if (R_SUCCEEDED(result)) {
                u64 current{};
                readback = timeGetCurrentTime(TimeType_UserSystemClock, &current);
                matches = R_SUCCEEDED(readback) && current >= *pendingClock_ && current - *pendingClock_ <= 5;
            }
        }
        if (R_FAILED(result) || !matches) {
            char text[150]{};
            std::snprintf(text, sizeof(text), "Horizon-Übernahme nicht bestätigt (Setzen 0x%08X, Lesen 0x%08X).",
                          result, readback);
            dateTimeResult_ = text;
        } else {
            dateTimeResult_ = "Horizon hat den Wert zurückgemeldet. Bitte nach einem Neustart erneut prüfen.";
        }
        cancelDateTimeEdit();
        row_ = 1;
        column_ = 1;
        controlCount_ = 0;
    }
