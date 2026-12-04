# Installation · NEBULØX OS 1.0.5 · Genesis Edition

## Frische Testinstallation

1. Konsole vollständig ausschalten und SD-Inhalt sowie emuMMC sichern. Eine CFW-fähige Switch, ein bereits funktionierender Startweg zu Hekate und eine eingerichtete, aktivierte emuMMC auf einer separaten Test-SD sind erforderlich.
2. SHA-256 von `NEBULOX-OS-1.0.5-MICRO-SD.zip` mit `SHA256SUMS.txt` vergleichen. Den ZIP-Inhalt oder den Inhalt von `Nebulox Micro SD` direkt ins Stammverzeichnis der Test-SD kopieren.
3. Hekate über den eingerichteten Startweg öffnen. Bei manuellem Payload-Start ist `payload.bin` der enthaltene Hekate-Payload. Unter **Launch** den Eintrag **NEBULOX OS 1.0.5 Genesis Edition - emuMMC** wählen. Das Standardprofil setzt eine aktive emuMMC voraus.
4. Unter **Einstellungen → Netzwerk → Network Shield** in der kontrollierten Testumgebung den integrierten DNS-Test ausführen. Die emuMMC-DNS-Basis liegt in `atmosphere/hosts/emummc.txt`. Das Ergebnis beschreibt die getesteten DNS-Abfragen.
5. Unter **Einstellungen → Audio** können alle drei WAVs ausgewählt werden. Der Originalsoundtrack ist für einen neuen Benutzerstand die Voreinstellung. Die Charaktere stehen unter **Design & Darstellung → Theme Center**.

## Upgrade und Rückfall

Auf einer funktionierenden NEBULØX-Installation 1.0.4 oder 1.0.5 mit kompatibler uLaunch-1.2.6-Laufzeit die drei vorhandenen Dateien `ulaunch/bin/uMenu/main`, `main.npdm` und `romfs.bin` sichern. Bei ausgeschalteter Konsole den Inhalt des **SD-UPGRADE**-ZIP ins SD-Stammverzeichnis kopieren und diese Dateien gemeinsam ersetzen.

Für neue Musikstücke die gewünschten WAVs aus `NEBULOX/music` des Komplettpakets hinzufügen. Gleichnamige eigene Dateien zuvor sichern. Das Upgrade-ZIP enthält ausschließlich HOME. Bootprofile, emuMMC, Netzwerkschutz, PINs, Spielstände und persönliche Einstellungen verbleiben auf der Karte.

Für das Startbild und den Stock-Eintrag das separate **BOOT-PROFILES-UPGRADE** verwenden. Bei einem unveränderten 1.0.5-Standardprofil zuerst `bootloader/hekate_ipl.ini` sichern und dann das ZIP ins SD-Stammverzeichnis kopieren. Für eigene Startprofile nur das BMP kopieren, die `logopath`-Zeile im eigenen NEBULØX-emuMMC-Eintrag ergänzen und den Stock-Abschnitt einmalig übernehmen. Die beiden Einträge erscheinen unter **Launch**. [Bootprofile und Rückfall](Documentation/BOOT_PROFILES.md)

Für den Rückfall die drei gesicherten Dateien gemeinsam zurückkopieren. Wer aus 1.0.5 auf 1.0.4 zurückkehrt, kann vorher ein klassisches Theme auswählen. Für einen Rückfall nach einer frischen Installation steht das vor dem Test gesicherte Kartenabbild zur Verfügung.

[Hardwareabnahme](Documentation/HARDWARE_ACCEPTANCE.md)

Der [Update Manager](Documentation/UPDATE_MANAGER.md) bietet einen separaten Weg für kompatible, signierte HOME-Updates. Bei einem fehlgeschlagenen HOME-Austausch kann die vorherige HOME-Datei aus dem SD-Rollback-ZIP wiederhergestellt werden.
