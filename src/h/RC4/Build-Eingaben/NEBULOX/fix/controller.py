"""Theme-aware Controller overview layered over the existing system applets."""


def edit(text: str) -> str:
    def replace(old: str, new: str) -> None:
        nonlocal text
        matches = text.count(old)
        if matches != 1:
            raise ValueError(f'Controller patch expected one anchor, got {matches}: {old[:92]}')
        text = text.replace(old, new, 1)

    replace(
        '        hidLaCreateControllerSupportArg(&args);\n'
        '        native_home::logLifecycle("controller-pair-begin",',
        '        hidLaCreateControllerSupportArg(&args);\n'
        '        if (!systemMenu) {\n'
        '            // The pairing applet supports tinting the player-box outlines.\n'
        '            args.hdr.enable_identification_color = 1;\n'
        '            for (auto& color : args.identification_color) color = {Cyan.r, Cyan.g, Cyan.b, 255};\n'
        '        }\n'
        '        native_home::logLifecycle("controller-pair-begin",',
    )

    replace(
        '            infoLine("Empfindlichkeit / Vibration", premium::Unavailable, x, 381, 798);\n'
        '        } else if (settingsPane_ == 3) networkRows(x, 246);',
        '            infoLine("Empfindlichkeit / Vibration", premium::Unavailable, x, 381, 798);\n'
        '            refButton({x, 458, 392, 54}, "Controller verwalten", Action::PairController, 2, 1, 1);\n'
        '        } else if (settingsPane_ == 3) networkRows(x, 246);',
    )

    replace(
        'Action::Gallery, Action::System, Action::System, Action::Quit};\n'
        '            constexpr int params[]{0, 0, static_cast<int>(Section::Mods), static_cast<int>(Section::Saves), 0, 5, 1, 0};',
        'Action::Gallery, Action::PairController, Action::System, Action::Quit};\n'
        '            constexpr int params[]{0, 0, static_cast<int>(Section::Mods), static_cast<int>(Section::Saves), 0, 0, 1, 0};',
    )

    replace(
        '            case Action::PairController: showGlassDialog(Overlay::Controllers); break;',
        '            case Action::PairController:\n'
        '                if (overlay_ == Overlay::Quick) closeOverlay();\n'
        '                showGlassDialog(Overlay::Controllers);\n'
        '                break;',
    )

    replace(
        '''    void controllerDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({138, 87, 1004, 550});
        mark(1, 172, 121, Cyan);
        ui_.label("Controller", 220, 111, 36, White, 846);
        ui_.label("Verbundene Eingabegeräte", 221, 155, 18, Muted, 820);
        ui_.line(171, 199, 1109, 199, paletteDivider());''',
        '''    void controllerDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({108, 72, 1064, 568});
        ui_.panel({138, 101, 56, 54}, false, true);
        mark(1, 156, 118, Cyan);
        ui_.label("Controller", 211, 94, 34, White, 665);
        ui_.label("Verbundene Eingabegeräte", 212, 137, 18, Muted, 661);
        ui_.line(138, 180, 1140, 180, paletteDivider());''',
    )

    replace(
        '''            const SDL_Rect card{171 + connected % 3 * 315, 219 + connected / 3 * 94, 302, 80};
            ++connected;
            ui_.panel(card);
            mark(1, card.x + 14, card.y + 23, Cyan);
            ui_.label(type, card.x + 54, card.y + 11, 18, White, 233);
            const std::string slot = i == 0 ? "Handheld" : "Spieler " + std::to_string(i);
            ui_.label(slot, card.x + 54, card.y + 46, 17, Muted, 123);
            HidPowerInfo power{};
            hidGetNpadPowerInfoSingle(id, &power);
            if (power.is_powered || power.is_charging) {
                const auto level = std::min(power.battery_level, 4u);
                for (unsigned bar = 0; bar < 4; ++bar)
                    ui_.roundedRect({card.x + 213 + static_cast<int>(bar) * 15, card.y + 52, 10, 8},
                                    bar < level ? Cyan : paletteDivider());
            }
        }
        if (!connected)
            ui_.label("Keine Eingabegeräte in dieser HOME-Sitzung erkannt.", 171, 274, 23, Muted, 938);

        ui_.line(171, 512, 1109, 512, paletteDivider());
        refButton({171, 540, 332, 58}, "Koppeln / Reihenfolge", Action::GripOrder, 0, 0, 1);
        refButton({518, 540, 370, 58}, "Nintendo-Controlleroptionen", Action::SystemControllers, 0, 1);
        refButton({903, 540, 206, 58}, "Zurück", Action::Cancel, 0, 2);''',
        '''            const SDL_Rect card{138 + connected % 3 * 338, 204 + connected / 3 * 86, 326, 72};
            ++connected;
            ui_.panel(card);
            mark(1, card.x + 17, card.y + 25, Cyan);
            ui_.label(type, card.x + 52, card.y + 10, 18, White, card.w - 66);
            const std::string slot = i == 0 ? "Handheld" : "Spieler " + std::to_string(i);
            ui_.label(slot, card.x + 52, card.y + 41, 16, Muted, 120);
            HidPowerInfo power{};
            hidGetNpadPowerInfoSingle(id, &power);
            if (power.is_powered || power.is_charging) {
                if (power.is_charging) ui_.label("Lädt", card.x + 206, card.y + 41, 16, Muted, 39);
                const auto level = std::min(power.battery_level, 4u);
                for (unsigned bar = 0; bar < 4; ++bar)
                    ui_.roundedRect({card.x + 249 + static_cast<int>(bar) * 15, card.y + 47, 10, 8},
                                    bar < level ? Cyan : paletteDivider());
            }
        }

        const auto count = std::to_string(connected) + (connected == 1 ? " Gerät erkannt" : " Geräte erkannt");
        ui_.centered(count, {894, 108, 246, 36}, 16, connected ? Cyan : Muted);
        if (!connected) {
            ui_.panel({138, 234, 1002, 137});
            ui_.centered("Keine Eingabegeräte in dieser HOME-Sitzung erkannt.", {158, 264, 962, 45}, 22, Muted);
        }

        ui_.line(138, 468, 1140, 468, paletteDivider());
        ui_.label("Für Kopplung und weitere Optionen öffnet sich das Nintendo-Systemfenster.",
                  138, 485, 18, Muted, 1002);
        refButton({138, 530, 320, 58}, "Koppeln / Reihenfolge", Action::GripOrder, 0, 0, 1);
        refButton({474, 530, 410, 58}, "Nintendo-Controlleroptionen", Action::SystemControllers, 0, 1, 4);
        refButton({900, 530, 240, 58}, "Zurück", Action::Cancel, 0, 2);''',
    )

    return text
