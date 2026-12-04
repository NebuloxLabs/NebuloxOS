# Hardwareabnahme · NEBULØX OS 1.0.5 · Genesis Edition

## Bestätigte frühere Befunde

- NebuloxLabs bestätigte am 03.12.2026 die Darstellung aller fünf Character-Themes auf Switch. Die Fotos späterer Stände belegen die Theme-Center-Ansicht und die Ladeanzeige und zeigen die gemeldeten Menübalken-Abweichungen in `3fca9b6`.
- Touch-Coverflow, korrigierte RAM-Anzeige und Cheat-Aktivierung wurden im 1.0.4-Zweig auf Switch bestätigt. Spielstandtransfer mit Minecraft, GameCard-Start, DNS-Tests und Downloads haben eigene dokumentierte Hardwarebefunde aus ihren jeweiligen Builds.
- Alle bestätigten Befunde gelten für ihre jeweiligen Teststände. Die Benutzerangabe, dass der aktuelle Entwicklungsstand als Release-Basis dient, ersetzt keine Einzelabnahme des neu zusammengestellten ZIP-Inhalts.

## Exakter Paketstand 1.0.5 · Hardware-UNTESTED

1. Frische Test-SD mit vorbereiteter emuMMC starten sowie separate Upgrade-SD von 1.0.4 prüfen. Versionsanzeige, Bootscreen und Rückkehr aus Homebrew kontrollieren.
2. Erstes WLAN-Profil, IPv4, AutoConnect nach Standby, integrierte DNS-Prüfung mit 35 Einträgen je Resolver, zulässige Downloads und lokalen Save-Transfer getrennt prüfen.
3. Alle zehn Themes, zurückgesetzte und persistierte Auswahl, Controller und Touch, NØXI-3D-, LUMI- und VYRA-Zeilen, Ladeanzeige und GameCard-Status prüfen.
4. Alle drei WAV-Dateien einzeln starten und wechseln. Lautstärke ändern, Musik manuell deaktivieren und gespeicherten Zustand nach Neustart sowie nach Upgrade prüfen.
5. TV-Größenänderung im Dock und bei Homebrew separat bewerten. GameCards, Cheat-TXT und Live-Aktivierung, Systemtools sowie den weiterhin **Hardware-UNTESTED** geführten Update Manager prüfen.
6. Rollback auf die zuvor gesicherten HOME-Dateien testen. Die Freigabe nach erfolgreicher Abnahme dokumentieren.
7. Mit Hekate **Launch → NEBULOX OS 1.0.5 Genesis Edition - emuMMC** starten und das Planetenmotiv vor HOS sowie den ursprünglichen HOME-Bootscreen prüfen. Den separaten Stock-Eintrag **Nintendo OFW - sysMMC** mit aktivierter emuMMC-Konfiguration auswählen und den Start von Nintendo HOME im originalen System bestätigen. Beides bleibt **Hardware-UNTESTED**. [Profile und Rückfall](BOOT_PROFILES.md)

## Update Manager · 04.12.2026

Der frühere Test-Installer wechselte zwischen 05:10 und 05:11 Uhr vor Ort von 1.0.5 auf 1.0.6-TEST. Screenshots zeigen die gemeldete Signatur- und SHA-256-Prüfung, Sicherung und Installation und die neue Version nach dem vollständigen Neustart. Das Character-Theme blieb laut Entwickler erhalten. Dies ist der Hardware-PASS für den separaten Testbuild.

Für den permanenten Manager bleiben lokale und Online-Abnahme **Hardware-UNTESTED**. Die Matrix steht in [UPDATE_MANAGER.md](UPDATE_MANAGER.md).
