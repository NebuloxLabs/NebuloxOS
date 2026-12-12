def replace(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def edit(text):
    text = replace(text, 'CheatTab, CheatEntry, ApplyCheat, Search, GameSection,',
                   'CheatTab, CheatEntry, ApplyCheat, RefreshCheats, Search, GameSection,')
    text = replace(text, '''        cheatReturn_ = page_ == Page::Detail ? Page::Detail : Page::Home;
        cheatGameIndex_ = selected_;
        cheatTitle_ = library_->idAt(cheatGameIndex_);''', '''        cheatReturn_ = page_ == Page::Detail ? Page::Detail : Page::Home;
        const bool fromGameDetails = page_ == Page::Detail && overlay_ == Overlay::None;
        cheatGameIndex_ = selected_;
        if (!fromGameDetails) {
            const u64 paused = native_home::suspendedTitle();
            for (int i = 0; paused && i < library_->count(); ++i) {
                if (library_->idAt(i) != paused) continue;
                cheatGameIndex_ = i;
                break;
            }
        }
        cheatTitle_ = library_->idAt(cheatGameIndex_);''')
    text = replace(text, 'if (cheatTab_ != 0 || !report_.cheatView || report_.cheatView->title != cheatTitle_ ||',
                   'if ((cheatTab_ != 0 && cheatTab_ != 2) || !report_.cheatView || report_.cheatView->title != cheatTitle_ ||')
    text = replace(text, 'return entry && entry->liveEnabled.has_value() && report_.cheatView->settingsWritable &&',
                   'return cheatTab_ == 0 && entry && entry->liveEnabled.has_value() && report_.cheatView->settingsWritable &&')
    text = replace(text, 'openManagement(tab == 1 ? Section::Mods : (tab == 0 ? Section::Cheats : Section::Overview));',
                   'openManagement(tab == 1 ? Section::Mods : (tab == 3 ? Section::Overview : Section::Cheats));')
    text = replace(text, '            case Action::ApplyCheat: applySelectedCheat(); break;\n',
                   '            case Action::ApplyCheat: applySelectedCheat(); break;\n'
                   '            case Action::RefreshCheats: chooseCheatTab(cheatTab_); break;\n')

    start = text.index('    void cheatsView() {')
    end = text.index('    void cheatSearch() {', start)
    text = text[:start] + '''    void cheatsView() {
        viewTitle("Cheat Manager");
        const auto* title = library_->cached(cheatGameIndex_);
        if (title && title->cover) ui_.roundedImage(title->cover, {42, 81, 106, 106}, 12);
        if (title) {
            ui_.label(title->name, 170, 99, 26, White, 570);
            if (!title->publisher.empty()) ui_.label(title->publisher, 170, 139, 18, Muted, 570);
        }
        char tid[24]{};
        std::snprintf(tid, sizeof(tid), "%016llX", static_cast<unsigned long long>(cheatTitle_));
        ui_.label(std::string("Title-ID  ") + tid, 170, 169, 16, Muted, 574);

        const bool cheats = cheatTab_ == 0;
        const bool codes = cheatTab_ == 2;
        const auto* liveView = report_.cheatView && report_.cheatView->title == cheatTitle_
            ? &*report_.cheatView : nullptr;
        const bool verified = liveView && !liveView->build.empty();
        if (cheats || codes) {
            ui_.panel({765, 81, 465, 108});
            const bool fromLoader = verified && liveView->buildFromLoader;
            ui_.label(fromLoader ? "Build-ID (Loader)" : "Build-ID", 784, 98, 18, White, 170);
            ui_.label(verified ? liveView->build : "Unbestätigt", 968, 98, 18, verified && !fromLoader ? Cyan : Muted, 238);
            ui_.line(784, 134, 1212, 134, paletteDivider());
            ui_.label("Live-Zugriff", 784, 144, 18, White, 170);
            const bool live = cheats && liveView && liveView->settingsWritable &&
                std::ranges::any_of(liveView->entries, [](const auto& entry) { return entry.liveEnabled.has_value(); });
            ui_.label(reportPending_ ? "Wird geprüft …" : (live ? "Für geladene Cheats" : "Lesemodus"),
                      968, 144, 18, live ? Cyan : Muted, 238);
        }

        constexpr const char* tabs[]{"Cheats", "Mods", "Codes", "Favoriten"};
        for (int i = 0; i < 4; ++i)
            refButton({42 + 165 * i, 205, 152, 48}, tabs[i], Action::CheatTab, 1, i, -1, i, cheatTab_ == i);
        if (cheatReturn_ == Page::Home && library_->count() > 1)
            ui_.label("L / R  Spiel wählen", 773, 222, 18, Muted, 440);
        ui_.panel({42, 271, 602, 385});
        ui_.panel({662, 271, 568, 385});
        if (cheatTab_ == 3) {
            ui_.label("Favoriten sind in diesem Stand noch nicht verfügbar.", 70, 300, 18, Muted, 545);
            return;
        }

        button({56, 283, 574, 41}, cheatQuery_.empty() ? "Einträge suchen …" : cheatQuery_, Action::Search, 2, 0);
        const auto rows = filteredCheats();
        const size_t first = cheatPage_ * 7;
        const size_t end = std::min(rows.size(), first + 7);
        if (rows.empty()) {
            const auto empty = reportPending_ ? "Wird gelesen …" : !cheatQuery_.empty() ? "Keine Treffer"
                : !cheats && !codes ? report_.message : "Keine lokalen Einträge für diesen Titel.";
            ui_.wrappedLabel(empty, {70, 350, 550, 100}, 18, Muted);
        }
        for (size_t i = first; i < end; ++i) {
            const int index = rows[i];
            const int row = 3 + static_cast<int>(i - first);
            const SDL_Rect box{55, 332 + (row - 3) * 39, 576, 36};
            const bool active = focus(row, 0) || cheatEntry_ == index;
            ui_.panel(box, active);
            if (cheats) {
                const int top = box.y + 10;
                ui_.roundedRect({71, top, 16, 16}, active ? Cyan : InactiveIcon, 4);
                ui_.roundedRect({72, top + 1, 14, 14}, {11, 23, 40, 255}, 3);
                if (const auto* state = cheatState(index); state && state->liveEnabled.value_or(false))
                    ui_.roundedRect({75, top + 4, 8, 8}, Cyan, 2);
            }
            const int inset = cheats ? 47 : 15;
            ui_.label(report_.entries[index].title, box.x + inset, box.y + 3, 18, White, box.w - inset - 11);
            add(box, Action::CheatEntry, row, 0, index);
        }
        if (cheatPage_) button({56, 612, 156, 36}, "Vorherige", Action::Scroll, 10, 0, -1);
        if (end < rows.size()) button({222, 612, 143, 36}, "Nächste", Action::Scroll, 10, 1, 1);
        const bool valid = cheatEntry_ >= 0 && cheatEntry_ < static_cast<int>(report_.entries.size());
        if (valid) ui_.wrappedTitle(report_.entries[cheatEntry_].title, {688, 292, 515, 75});
        else ui_.label("Eintrag auswählen", 688, 298, 26, White, 512);
        const auto* state = cheatState(cheatEntry_);
        if (cheats) {
            if (valid) ui_.label(report_.entries[cheatEntry_].detail, 688, 373, 18, Cyan, 510);
            if (state) {
                const char* liveStatus = state->liveEnabled ? (*state->liveEnabled ? "Live · EIN" : "Live · AUS")
                    : verified && liveView->process ? "Live · Code nicht eindeutig geladen" : "Live · Lesemodus";
                const char* savedStatus = state->savedEnabled
                    ? (*state->savedEnabled ? "Gespeichert · EIN" : "Gespeichert · AUS") : "Gespeichert · kein Eintrag";
                ui_.label(liveStatus, 688, 414, 18, Muted, 510);
                ui_.label(savedStatus, 688, 444, 18, Muted, 510);
            }
            if (canApplyCheat(state))
                refButton({688, 523, 515, 48}, *state->liveEnabled ? "Cheat ausschalten" : "Cheat einschalten", Action::ApplyCheat, 11, 1);
            else ui_.wrappedLabel(reportPending_ ? "Cheat-Status wird geprüft …" : report_.message,
                                  {688, 475, 515, 93}, 18, Muted);
        } else if (codes && state) {
            ui_.label("Profil  " + state->build, 688, 372, 18, Cyan, 515);
            std::string_view code(state->code);
            int y = 407;
            for (; !code.empty() && y < 545; y += 22) {
                const auto lineEnd = code.find('\\n');
                ui_.label(std::string(code.substr(0, lineEnd)), 688, y, 16, White, 515);
                code.remove_prefix(lineEnd == std::string_view::npos ? code.size() : lineEnd + 1);
            }
            if (!code.empty()) ui_.label("…", 688, 547, 16, Muted, 515);
        } else if (valid) {
            ui_.wrappedLabel(report_.entries[cheatEntry_].detail, {688, 382, 515, 144}, 18, Muted);
        } else if (codes) {
            ui_.wrappedLabel(reportPending_ ? "Lokale Profile werden gelesen …" : report_.message,
                             {688, 475, 515, 93}, 18, Muted);
        }
        if (!reportPending_)
            refButton({688, 584, 515, 46}, "Erneut prüfen", Action::RefreshCheats, 12, 1);
    }

''' + text[end:]
    return replace(text, '''                if (!report_.cheatNotice.empty()) notice(report_.cheatNotice);''',
                   '''                if (report_.cheatView) {
                    const auto& view = *report_.cheatView;
                    native_home::logLifecycle("cheat-check", "title=%016llX build=%s local=%zu status=%s",
                                              static_cast<unsigned long long>(view.title),
                                              view.build.empty() ? "-" : view.build.c_str(), view.entries.size(),
                                              view.message.c_str());
                }
                if (!report_.cheatNotice.empty()) notice(report_.cheatNotice);''')
