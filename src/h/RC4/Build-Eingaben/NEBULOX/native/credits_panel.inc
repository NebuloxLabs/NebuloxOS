    struct Credit {
        const char* title;
        const char* attribution;
        const char* source;
    };

    static constexpr std::array Credits{
        Credit{"NEBULØX OS", "Projekt und kreative Leitung · NebuloxLabs",
               "Native-HOME-Oberfläche, Premium Glass, 3D-Coverflow und Spielstatistik von NebuloxLabs."},
        Credit{"uLaunch / uSystem / uLoader", "XorTroll · GPL-2.0 · uLaunch-Grundlage und Laufzeitkomponenten",
               "https://github.com/XorTroll/uLaunch"},
        Credit{"Atmosphère", "Atmosphère Contributors · GPL-2.0 mit dokumentierten Ausnahmen",
               "https://github.com/Atmosphere-NX/Atmosphere"},
        Credit{"Hekate / Nyx", "CTCaer und Mitwirkende · GPL-2.0",
               "https://github.com/CTCaer/hekate"},
        Credit{"MissionControl", "ndeadly · GPL-2.0 · Erweiterte Bluetooth-Controller-Kompatibilität",
               "https://github.com/ndeadly/MissionControl"},
        Credit{"HATS / 90DNS Tester", "sthetix · Technische Referenz für Network Shield und DNS-Diagnostik",
               "https://github.com/sthetix"},
        Credit{"Switch 90DNS Tester", "Nexrem & Contributors · Ursprüngliche DNS-Tester-Implementierung",
               "https://github.com/meganukebmp/Switch_90DNS_tester"},
        Credit{"libnx", "switchbrew Contributors · ISC-Lizenz",
               "https://github.com/switchbrew/libnx · Toolchain und Switch-Ports: devkitPro"},
        Credit{"nx-hbloader / nx-hbmenu", "switchbrew Contributors · ISC-Lizenz",
               "https://github.com/switchbrew"},
        Credit{"NEBULØX USB", "NebuloxLabs-Erweiterung auf Basis von sysHaze mit Atmosphère-Bibliotheken · GPL-2.0",
               "https://github.com/masagrator/sysHaze"},
        Credit{"SDL2 / SDL_image / SDL_ttf", "SDL Contributors · zlib-Lizenz",
               "https://github.com/libsdl-org"},
        Credit{"Noto Sans", "The Noto Project Authors · SIL Open Font License 1.1",
               "https://github.com/notofonts/latin-greek-cyrillic"},
        Credit{"Lizenzen und Quellen", "Ausführliche Lizenztexte und Quellenzuordnung stehen in der Release-Dokumentation.",
               "LICENSES/ · THIRD_PARTY_NOTICES.md · SOURCE_MANIFEST.md"},
    };
    static constexpr int CreditsVisible = 3;
    static constexpr int CreditsLastPage = (static_cast<int>(Credits.size()) - 1) / CreditsVisible;
    int creditsPage_ = 0;

    void scrollCredits(int direction) {
        creditsPage_ = std::clamp(creditsPage_ + direction, 0, CreditsLastPage);
        if (column_ == 1 && creditsPage_ == 0) column_ = CreditsLastPage ? 2 : 0;
        if (column_ == 2 && creditsPage_ == CreditsLastPage) column_ = CreditsLastPage ? 1 : 0;
        controlCount_ = 0;
    }

    void creditsDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({72, 56, 1136, 608});
        const auto verbatim = Graphics::Content::Verbatim;
        ui_.label("Credits", 101, 77, 34, Cyan, 1076);
        ui_.label("NEBULØX OS " NEBULOX_RELEASE_DISPLAY,
                  101, 119, 26, White, 1076, verbatim);
        ui_.label("Created by NebuloxLabs", 101, 155, 22, White, 1076, verbatim);
        ui_.line(101, 191, 1176, 191, paletteDivider());

        const int begin = creditsPage_ * CreditsVisible;
        const int end = std::min(begin + CreditsVisible, static_cast<int>(Credits.size()));
        for (int index = begin; index < end; ++index) {
            const int row = index - begin;
            const auto& credit = Credits[index];
            const int y = 205 + row * 122;
            ui_.panel({101, y, 1075, 113});
            ui_.label(credit.title, 120, y + 10, 22, Cyan, 1037);
            ui_.wrappedLabel(credit.attribution, {120, y + 36, 1037, 42}, 18, White);
            ui_.wrappedLabel(credit.source, {120, y + 80, 1037, 30}, 16, Muted,
                             index == 0 ? Graphics::Content::Interface : verbatim);
        }
        refButton({101, 589, 203, 46}, "Zurück", Action::Cancel, 0, 0);
        if (creditsPage_ > 0)
            refButton({591, 589, 224, 46}, "Vorherige", Action::CreditsScroll, 0, 1, -1, -1);
        if (creditsPage_ < CreditsLastPage)
            refButton({828, 589, 224, 46}, "Nächste", Action::CreditsScroll, 0, 2, -1, 1);
        const auto range = (end - begin == 1 ? std::to_string(end) :
            std::to_string(begin + 1) + "–" + std::to_string(end)) + " / " + std::to_string(Credits.size());
        ui_.centered(range, {1060, 589, 116, 46}, 18, Muted, verbatim);
    }
