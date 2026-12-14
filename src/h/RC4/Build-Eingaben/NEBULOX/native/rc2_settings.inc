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

    static constexpr int ZoneRows = 6;

    static SDL_Rect clockFieldBox(int index) {
        return {386 + index * 159, 338, 146, 133};
    }

    static std::string zoneFilter(std::string text) {
        for (auto& ch : text)
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
        return text;
    }

    static std::string zoneLabel(std::string_view name) {
        constexpr std::pair<std::string_view, std::string_view> aliases[]{
            {"Europe/Berlin", "Berlin"}, {"Europe/London", "London"}, {"Europe/Paris", "Paris"},
            {"America/New_York", "New York"}, {"Asia/Tokyo", "Tokio"}
        };
        for (const auto& [id, label] : aliases)
            if (name == id) return std::string(label);
        std::string label(name.substr(name.rfind('/') + 1));
        std::replace(label.begin(), label.end(), '_', ' ');
        return label;
    }

    void filterZones() {
        zoneMatches_.clear();
        const auto query = zoneFilter(zoneQuery_);
        for (size_t i = 0; i < zoneEntries_.size(); ++i)
            if (zoneEntries_[i].filter.find(query) != std::string::npos) zoneMatches_.push_back(i);
        zonePage_ = 0;
    }

    bool loadZones() {
        zoneEntries_.clear();
        s32 total = 0;
        if (R_FAILED(timeGetTotalLocationNameCount(&total)) || total <= 0 || total > 2048) return false;
        std::array<TimeLocationName, 32> batch{};
        for (s32 index = 0; index < total;) {
            const auto requested = std::min<s32>(total - index, static_cast<s32>(batch.size()));
            s32 count = 0;
            if (R_FAILED(timeLoadLocationNameList(index, batch.data(), requested, &count)) ||
                count <= 0 || count > requested) return false;
            for (s32 i = 0; i < count; ++i) {
                auto name = zoneName(batch[i]);
                if (name.empty()) continue;
                auto label = zoneLabel(name);
                auto filter = zoneFilter(label + " " + name);
                zoneEntries_.push_back({batch[i], std::move(name), std::move(label), std::move(filter)});
            }
            index += count;
        }
        std::ranges::sort(zoneEntries_, {}, &ZoneEntry::filter);
        zoneQuery_.clear();
        filterZones();
        return !zoneEntries_.empty();
    }

    void renderZonePicker(int x, std::string_view current) {
        refButton({x, 151, 252, 45}, "Zeitzonen suchen", Action::ZoneSearch, 1, 1);
        ui_.label(zoneQuery_.empty() ? ui_.localized("Alle Systemzeitzonen") : ui_.localized("Suche: ") + zoneQuery_,
                  x + 267, 163, 18, Muted, 510, Graphics::Content::Localized);
        const int start = zonePage_ * ZoneRows;
        const int end = std::min(start + ZoneRows, static_cast<int>(zoneMatches_.size()));
        if (start == end) ui_.label("Keine passende Zeitzone gefunden.", x, 226, 22, White, 750);
        for (int item = start; item < end; ++item) {
            const auto& entry = zoneEntries_[zoneMatches_[item]];
            const auto box = SDL_Rect{x, 207 + (item - start) * 47, 788, 43};
            const bool active = entry.name == current;
            const bool focused = focus(item - start + 2, 1);
            ui_.panel(box, focused, active);
            ui_.label(entry.label, x + 14, box.y + 7, 18, active || focused ? Cyan : White, 290,
                      Graphics::Content::Verbatim);
            ui_.label(entry.name, x + 312, box.y + 10, 16, Muted, 345, Graphics::Content::Verbatim);
            if (active) ui_.label("Aktuell", x + 673, box.y + 10, 16, Cyan, 103);
            add(box, Action::ZoneRow, item - start + 2, 1, item);
        }
        if (zonePage_ > 0) refButton({x, 504, 227, 44}, "Vorherige", Action::ZonePage, 8, 1, -1, -1);
        if (end < static_cast<int>(zoneMatches_.size()))
            refButton({x + 244, 504, 227, 44}, "Nächste", Action::ZonePage, 8, 2, -1, 1);
        refButton({x + 489, 504, 297, 44}, "Abbrechen", Action::DateTimeCancel, 8, 3);
        ui_.label(std::to_string(zoneMatches_.size()) + " Zeitzonen  ·  Seite " + std::to_string(zonePage_ + 1),
                  x, 559, 16, Muted, 786);
    }

    static Result readAutomaticClock(bool& enabled) {
        u8 value{};
        const auto result = serviceDispatchOut(timeGetServiceSession(), 100, value);
        if (R_FAILED(result)) return result;
        if (value > 1) return MAKERESULT(Module_Libnx, LibnxError_BadInput);
        enabled = value != 0;
        return 0;
    }

    void refreshAutomaticClock() {
        const auto now = SDL_GetTicks64();
        if (now < nextAutomaticClockRead_) return;
        nextAutomaticClockRead_ = now + 1000;
        bool enabled = false;
        automaticClock_ = R_SUCCEEDED(readAutomaticClock(enabled)) ? std::optional(enabled) : std::nullopt;
    }

    void toggleAutomaticClock() {
        if (!dateTimeEditorActive() || clockDraft_ || zonePicker_ || pendingZone_) return;
        bool previous = false;
        const auto read = readAutomaticClock(previous);
        if (R_FAILED(read)) {
            automaticClock_.reset();
            dateTimeResult_ = "Horizon konnte die aktuelle Zeitautomatik nicht lesen.";
            nextAutomaticClockRead_ = 0;
            return;
        }

        const u8 requested = previous ? 0 : 1;
        const auto set = serviceDispatchIn(timeGetServiceSession(), 101, requested);
        bool applied = false, saved = false;
        Result readback = readAutomaticClock(applied), persist{};
        const auto settings = setsysInitialize();
        if (R_SUCCEEDED(settings)) {
            persist = setsysIsUserSystemClockAutomaticCorrectionEnabled(&saved);
            if (R_SUCCEEDED(set) && R_SUCCEEDED(readback) && applied == (requested != 0) &&
                R_SUCCEEDED(persist) && saved != applied) {
                persist = setsysSetUserSystemClockAutomaticCorrectionEnabled(applied);
                if (R_SUCCEEDED(persist)) persist = setsysIsUserSystemClockAutomaticCorrectionEnabled(&saved);
            }
            setsysExit();
        } else persist = settings;

        readback = readAutomaticClock(applied);
        automaticClock_ = R_SUCCEEDED(readback) ? std::optional(applied) : std::nullopt;
        nextAutomaticClockRead_ = 0;
        if (R_SUCCEEDED(set) || (automaticClock_ && *automaticClock_ != previous)) invalidateShield();
        if (R_SUCCEEDED(set) && automaticClock_ == std::optional(requested != 0) &&
            R_SUCCEEDED(persist) && saved == applied)
            dateTimeResult_ = applied ? "Automatische Zeitkorrektur ist eingeschaltet und gespeichert." :
                "Automatische Zeitkorrektur ist ausgeschaltet und gespeichert.";
        else
            dateTimeResult_ = "Horizon konnte die Änderung der Zeitautomatik nicht vollständig bestätigen.";
        native_home::logLifecycle("automatic-clock", "requested=%u set=0x%08X live=0x%08X live-enabled=%u saved=0x%08X saved-enabled=%u",
            unsigned(requested), set, readback, unsigned(applied), persist, unsigned(saved));
    }

    void dateTimeSettingsView(int x) {
        TimeCalendarTime local{};
        TimeCalendarAdditionalInfo additional{};
        TimeLocationName zone{};
        u64 timestamp{};
        const bool timeAvailable = R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &timestamp)) &&
            R_SUCCEEDED(timeToCalendarTimeWithMyRule(timestamp, &local, &additional));
        const bool zoneAvailable = R_SUCCEEDED(timeGetDeviceLocationName(&zone));
        if (zonePicker_ && !pendingZone_) {
            renderZonePicker(x, zoneAvailable ? zoneName(zone) : "");
            if (!dateTimeResult_.empty()) ui_.wrappedLabel(dateTimeResult_, {x, 585, 790, 48}, 18, White);
            return;
        }

        infoLine("Systemzeit", timeAvailable ? dateTimeText(local) : "Nicht verfügbar", x, 153, 790);
        infoLine("Zeitzone", zoneAvailable ? zoneName(zone) : "Nicht verfügbar", x, 209, 790);
        if (clockDraft_) {
            const auto time = *clockDraft_;
            constexpr const char* labels[]{"Tag", "Monat", "Jahr", "Stunde", "Minute"};
            const int values[]{time.day, time.month, time.year, time.hour, time.minute};
            ui_.label(clockFieldEditing_ ? "Hoch/Runter: Wert ändern   ·   A: Feldwert bestätigen" :
                          "Links/Rechts: Feld wählen   ·   A: Bearbeiten   ·   Runter: Aktionen",
                      x, 280, 18, Muted, 790);
            ui_.label("+: Übernehmen wählen   ·   B: Abbrechen   ·   Touch: Pfeile antippen", x, 309, 16, Muted, 790);
            for (int index = 0; index < 5; ++index) {
                const auto box = clockFieldBox(index);
                const auto cell = clock_editor::fieldCell(index);
                const bool active = focus(cell.row, cell.column);
                const auto color = active ? Cyan : White;
                ui_.panel(box, active);
                ui_.centered(labels[index], {box.x + 7, box.y + 29, box.w - 14, 25}, 18, color);
                char value[8]{};
                std::snprintf(value, sizeof(value), index == 2 ? "%04d" : "%02d", values[index]);
                ui_.centered(value, {box.x + 7, box.y + 56, box.w - 14, 44}, 34, color);
                ui_.centered("▲", {box.x, box.y + 3, box.w, 24}, 16, color);
                ui_.centered("▼", {box.x, box.y + 105, box.w, 24}, 16, color);
                add(box, Action::DateTimeField, cell.row, cell.column, index);
            }
            refButton({x, 491, 356, 49}, "Übernehmen", Action::DateTimeCommit, clock_editor::confirmCell().row, clock_editor::confirmCell().column);
            refButton({x + 383, 491, 325, 49}, "Abbrechen", Action::DateTimeCancel, clock_editor::ConfirmRow, 2);
        } else if (pendingZone_) {
            ui_.wrappedLabel("Neue Zeitzone: " + pendingDateTimeLabel_, {x, 290, 790, 62}, 22, White);
            refButton({x, 395, 356, 53}, "Übernehmen", Action::DateTimeCommit, clock_editor::FieldsRow, 1);
            refButton({x + 383, 395, 325, 53}, "Abbrechen", Action::DateTimeCancel, clock_editor::FieldsRow, 2);
        } else {
            refreshAutomaticClock();
            if (timeAvailable && zoneAvailable && automaticClock_ == false)
                refButton({x, 318, 360, 53}, "Datum & Uhrzeit einstellen", Action::DateTimeEdit, 1, 1, -1, 0);
            else {
                const SDL_Rect box{x, 318, 360, 53};
                ui_.panel(box);
                ui_.centered("Datum & Uhrzeit einstellen", box, 18, Muted);
            }
            if (automaticClock_)
                refButton({x, 392, 708, 53},
                    *automaticClock_ ? "Datum und Uhrzeit automatisch einstellen · Ein" :
                                       "Datum und Uhrzeit automatisch einstellen · Aus",
                    Action::DateTimeAutomatic, 2, 1);
            else
                ui_.label("Automatische Zeitkorrektur · Status nicht verfügbar", x, 408, 18, Muted, 790);
            if (automaticClock_ == true)
                ui_.label("Für eine manuelle Einstellung zuerst die Zeitautomatik ausschalten.", x, 464, 18, Muted, 790);
            if (zoneAvailable)
                refButton({x + 383, 318, 325, 53}, "Zeitzone auswählen", Action::DateTimeEdit, 1, 2, -1, 1);
        }
        if (!dateTimeResult_.empty()) ui_.wrappedLabel(dateTimeResult_, {x, 556, 790, 75}, 18, White);
    }

    void cancelDateTimeEdit() {
        clockDraft_.reset();
        clockFieldEditing_ = false;
        pendingZone_.reset();
        pendingDateTimeLabel_.clear();
        zonePicker_ = false;
        zoneMatches_.clear();
        zoneEntries_.clear();
    }

    bool dateTimeEditorActive() const {
        return page_ == Page::Design && overlay_ == Overlay::None && settingsPane_ == DateTimeSettingsPane;
    }

    void adjustDateTime(int index, int direction) {
        *clockDraft_ = clock_editor::step(*clockDraft_, clock_editor::DisplayFields.at(index), direction);
    }

    bool touchClockField(SDL_Point point) {
        if (!dateTimeEditorActive() || !clockDraft_) return false;
        for (int index = 0; index < 5; ++index) {
            const auto box = clockFieldBox(index);
            if (!SDL_PointInRect(&point, &box)) continue;
            clockField_ = index;
            clockFieldEditing_ = false;
            const auto cell = clock_editor::fieldCell(index);
            row_ = cell.row;
            column_ = cell.column;
            if (point.y < box.y + 29) adjustDateTime(index, 1);
            else if (point.y >= box.y + 102) adjustDateTime(index, -1);
            return true;
        }
        return false;
    }

    void turnZonePage(int direction) {
        const int last = zoneMatches_.empty() ? 0 : (static_cast<int>(zoneMatches_.size()) - 1) / ZoneRows;
        const int next = std::clamp(zonePage_ + direction, 0, last);
        if (next == zonePage_) return;
        zonePage_ = next;
        const int remaining = std::min(ZoneRows, static_cast<int>(zoneMatches_.size()) - next * ZoneRows);
        row_ = direction < 0 ? remaining + 1 : 2;
        column_ = 1;
        controlCount_ = 0;
    }

    bool moveDateTime(int dx, int dy) {
        if ((!dx && !dy) || !dateTimeEditorActive() || !column_) return false;
        if (clockDraft_) {
            const auto* target = focusedControl();
            if (target && target->action == Action::DateTimeField) {
                clockField_ = target->parameter;
                if (clockFieldEditing_) {
                    if (dy) adjustDateTime(clockField_, -dy);
                } else {
                    if (dx) clockField_ = clock_editor::fieldInput(clockField_, dx, 0).field;
                    const auto cell = dy > 0 ? clock_editor::actionBelow(clockField_) : clock_editor::fieldCell(clockField_);
                    row_ = cell.row;
                    column_ = cell.column;
                }
                return true;
            }
            if (row_ == clock_editor::ConfirmRow && dy < 0) {
                const auto cell = clock_editor::fieldCell(clockField_);
                row_ = cell.row;
                column_ = cell.column;
                return true;
            }
        }
        if (zonePicker_ && !pendingZone_ && dy && column_ == 1) {
            const int remaining = std::min(ZoneRows, static_cast<int>(zoneMatches_.size()) - zonePage_ * ZoneRows);
            if (dy > 0 && row_ == remaining + 1 && (zonePage_ + 1) * ZoneRows < static_cast<int>(zoneMatches_.size())) {
                turnZonePage(1);
                return true;
            }
            if (dy < 0 && row_ == 2 && zonePage_ > 0) {
                turnZonePage(-1);
                return true;
            }
        }
        return false;
    }

    void finishDateTimeEdit() {
        const bool zone = zonePicker_ || pendingZone_.has_value();
        cancelDateTimeEdit();
        row_ = 1;
        column_ = zone ? 2 : 1;
        navigation_.blockHeld();
        controlCount_ = 0;
    }

    void searchZones() {
        if (!zonePicker_ || pendingZone_) return;
        SwkbdConfig keyboard{};
        if (R_FAILED(swkbdCreate(&keyboard, 0))) { dateTimeResult_ = "Suche ist nicht verfügbar."; return; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetHeaderText(&keyboard, "Nach Stadt oder Zeitzone suchen");
        swkbdConfigSetInitialText(&keyboard, zoneQuery_.c_str());
        swkbdConfigSetStringLenMax(&keyboard, 63);
        char query[64]{};
        const auto result = swkbdShow(&keyboard, query, sizeof(query));
        swkbdClose(&keyboard);
        navigation_.requireNeutral();
        if (R_FAILED(result)) return;
        dateTimeResult_.clear();
        zoneQuery_ = query;
        filterZones();
        row_ = zoneMatches_.empty() ? 1 : 2;
        column_ = 1;
        controlCount_ = 0;
    }

    void selectZone(int index) {
        if (!zonePicker_ || index < 0 || static_cast<size_t>(index) >= zoneMatches_.size()) return;
        const auto& choice = zoneEntries_[zoneMatches_[index]];
        TimeZoneRule rule{};
        if (R_FAILED(timeLoadTimeZoneRule(&choice.value, &rule))) {
            dateTimeResult_ = "Horizon konnte die Regel dieser Zeitzone nicht laden.";
            return;
        }
        dateTimeResult_.clear();
        pendingZone_ = choice.value;
        pendingDateTimeLabel_ = choice.label + " (" + choice.name + ")";
        row_ = clock_editor::FieldsRow;
        column_ = 1;
        controlCount_ = 0;
    }

    void editDateTime(bool changeZone) {
        TimeLocationName zone{};
        dateTimeResult_.clear();
        if (!changeZone) {
            bool automatic = false;
            const auto result = readAutomaticClock(automatic);
            if (R_FAILED(result) || automatic) {
                dateTimeResult_ = automatic ? "Für die manuelle Einstellung zuerst die Zeitautomatik ausschalten." :
                    "Status der Zeitautomatik konnte nicht gelesen werden.";
                nextAutomaticClockRead_ = 0;
                return;
            }
        }
        if (R_FAILED(timeGetDeviceLocationName(&zone))) {
            dateTimeResult_ = "Die aktuelle Systemzeitzone konnte nicht gelesen werden.";
            return;
        }
        if (changeZone) {
            if (!loadZones()) {
                dateTimeResult_ = "Horizon konnte die Liste der Zeitzonen nicht bereitstellen.";
                return;
            }
            zonePicker_ = true;
            const auto current = zoneName(zone);
            const auto found = std::ranges::find(zoneEntries_, current, &ZoneEntry::name);
            const auto index = found == zoneEntries_.end() ? 0 : static_cast<int>(found - zoneEntries_.begin());
            zonePage_ = index / ZoneRows;
            row_ = 2 + index % ZoneRows;
        } else {
            TimeCalendarTime local{};
            TimeCalendarAdditionalInfo additional{};
            u64 now{};
            if (R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &now)) ||
                R_FAILED(timeToCalendarTimeWithMyRule(now, &local, &additional))) {
                dateTimeResult_ = "Horizon-Systemzeit konnte nicht gelesen werden.";
                return;
            }
            pendingClockZone_ = zone;
            clockDraft_ = clock_editor::bounded({local.year, local.month, local.day, local.hour, local.minute});
            clockField_ = 0;
            row_ = clock_editor::FieldsRow;
        }
        column_ = 1;
        controlCount_ = 0;
    }

    static bool sameClockContext(const TimeSystemClockContext& a, const TimeSystemClockContext& b) {
        return a.offset == b.offset && a.timestamp.time_point == b.timestamp.time_point &&
            std::memcmp(&a.timestamp.source_id, &b.timestamp.source_id, sizeof(a.timestamp.source_id)) == 0;
    }

    void commitManualSystemTime(u64 requested) {
        const auto service = setsysInitialize();
        if (R_FAILED(service)) {
            dateTimeResult_ = "Horizon-Systemeinstellungen sind nicht verfügbar. Die Zeit wurde nicht geändert.";
            native_home::logLifecycle("manual-clock", "settings=0x%08X", service);
            return;
        }
        bool automatic = false;
        const auto policy = readAutomaticClock(automatic);
        if (R_FAILED(policy) || automatic) {
            setsysExit();
            dateTimeResult_ = automatic ? "Automatische Zeitkorrektur ist aktiv. Bitte zuerst in den Nintendo-Systemeinstellungen ausschalten." :
                "Status der automatischen Zeitkorrektur konnte nicht gelesen werden.";
            native_home::logLifecycle("manual-clock", "correction=0x%08X automatic=%u", policy, unsigned(automatic));
            return;
        }

        // The user clock is a view. Manual time is written to the standard local clock.
        const auto set = timeSetCurrentTime(TimeType_LocalSystemClock, requested);
        u64 local{}, user{};
        const auto localResult = timeGetCurrentTime(TimeType_LocalSystemClock, &local);
        const auto userResult = timeGetCurrentTime(TimeType_UserSystemClock, &user);
        const bool applied = R_SUCCEEDED(set) && R_SUCCEEDED(localResult) && R_SUCCEEDED(userResult) &&
            clock_editor::timeReadbackMatches(requested, local) && clock_editor::timeReadbackMatches(requested, user);
        if (R_SUCCEEDED(set)) invalidateShield();
        Result contextResult{}, storeResult{}, verifyResult{};
        bool persistent = false;
        if (applied) {
            TimeSystemClockContext active{}, saved{};
            contextResult = serviceDispatchOut(timeGetServiceSession_SystemClock(TimeType_LocalSystemClock), 2, active);
            if (R_SUCCEEDED(contextResult)) {
                verifyResult = setsysGetUserSystemClockContext(&saved);
                if (R_SUCCEEDED(verifyResult) && !sameClockContext(active, saved)) {
                    // Persist the context returned by Horizon, including its steady-clock source ID.
                    storeResult = setsysSetUserSystemClockContext(&active);
                    if (R_SUCCEEDED(storeResult)) verifyResult = setsysGetUserSystemClockContext(&saved);
                }
                persistent = R_SUCCEEDED(storeResult) && R_SUCCEEDED(verifyResult) && sameClockContext(active, saved);
            }
        }
        setsysExit();
        native_home::logLifecycle("manual-clock",
            "set=0x%08X local=0x%08X user=0x%08X live=%u context=0x%08X persist=0x%08X verify=0x%08X saved=%u",
            set, localResult, userResult, unsigned(applied), contextResult, storeResult, verifyResult, unsigned(persistent));
        if (persistent) {
            dateTimeResult_ = "Systemzeit und gespeicherter Horizon-Zeitkontext bestätigt. Nach Neustart und vor Downloads erneut prüfen.";
        } else if (applied) {
            dateTimeResult_ = "Systemzeit übernommen. Die dauerhafte Speicherung konnte nicht bestätigt werden.";
        } else {
            char text[165]{};
            std::snprintf(text, sizeof(text), "Systemzeit nicht bestätigt (Setzen 0x%08X, lokale Uhr 0x%08X, Systemzeit 0x%08X).",
                          set, localResult, userResult);
            dateTimeResult_ = text;
        }
    }

    void commitDateTimeEdit() {
        if (!clockDraft_ && !pendingZone_) return;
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
        } else if (clockDraft_) {
            TimeLocationName currentZone{};
            if (R_FAILED(timeGetDeviceLocationName(&currentZone)) ||
                zoneName(currentZone) != zoneName(pendingClockZone_)) {
                dateTimeResult_ = "Die Zeitzone hat sich geändert. Bitte Datum und Uhrzeit erneut auswählen.";
                finishDateTimeEdit();
                return;
            }
            const auto draft = *clockDraft_;
            const TimeCalendarTime local{u16(draft.year), u8(draft.month), u8(draft.day),
                                         u8(draft.hour), u8(draft.minute), 0, 0};
            u64 candidates[2]{};
            s32 count{};
            TimeCalendarTime verified{};
            TimeCalendarAdditionalInfo info{};
            if (R_FAILED(timeToPosixTimeWithMyRule(&local, candidates, 2, &count)) || count != 1 ||
                R_FAILED(timeToCalendarTimeWithMyRule(candidates[0], &verified, &info)) ||
                dateTimeText(verified) != dateTimeText(local)) {
                dateTimeResult_ = "Diese Ortszeit ist ungültig oder mehrdeutig. Wähle eine eindeutige Ortszeit.";
                return;
            }
            commitManualSystemTime(candidates[0]);
            finishDateTimeEdit();
            return;
        }
        if (R_SUCCEEDED(result)) invalidateShield();
        if (R_FAILED(result) || !matches) {
            char text[150]{};
            std::snprintf(text, sizeof(text), "Horizon-Übernahme nicht bestätigt (Setzen 0x%08X, Lesen 0x%08X).",
                          result, readback);
            dateTimeResult_ = text;
        } else {
            dateTimeResult_ = "Horizon hat den Wert zurückgemeldet. Bitte nach einem Neustart und vor Downloads Network Shield erneut prüfen.";
        }
        finishDateTimeEdit();
    }
