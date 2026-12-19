# NEBULØX OS 1.0.8 · Manuelle Installation

Lade [NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip) und [SHA256SUMS.txt](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/SHA256SUMS.txt) herunter. Prüfe den SHA-256-Wert des ZIP vor dem Entpacken. Deutsch und Englisch verwenden dasselbe Paket. Die Sprache lässt sich unter **Einstellungen → Sprache** ändern.

## Voraussetzungen

Eine vorhandene funktionsfähige emuMMC mit Atmosphère, Hekate/Nyx und uLaunch 1.2.6. Der geprüfte Stand verwendet emuMMC-Firmware 23.0.0, Atmosphère 1.12.3 und Hekate 6.5.6 mit Nyx 1.9.5. Offizielle Bezüge und SHA-256 stehen in [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv). Bei einer Erstinstallation von NEBULØX auf einer solchen emuMMC müssen die übrigen uLaunch-Dateien aus der offiziellen Quelle bereits eingerichtet sein. Bei einem Upgrade zuerst eine eventuell offene HOME-Update-Transaktion regulär abschließen.

## Dateien kopieren und starten

1. Switch vollständig ausschalten und microSD einschließlich bestehender HOME-, Recovery- und Konfigurationsdateien sichern.
2. ZIP entpacken und den **Inhalt des ZIP** ins Stammverzeichnis der microSD kopieren. Die aufgeführten Ordner mit den vorhandenen zusammenführen und nur die Dateien im Overlay ersetzen. Die Einzeldateien stehen in [OVERLAY-CONTENTS.sha256](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/OVERLAY-CONTENTS.sha256).
3. Das gewohnte emuMMC-Profil starten. Unter **Einstellungen → Systeminformationen** die HOME-Version 1.0.8 prüfen.

```text
microSD/
├── atmosphere/contents/0100000000001000/exefs.nsp
├── bootloader/
│   ├── nebulox-bootlogo.bmp
│   └── payloads/NEBULOX-AP03.bin
├── NEBULOX/                 (mitgelieferte Musik und Theme-Ressourcen)
└── ulaunch/bin/uMenu/
    ├── main
    ├── main.npdm
    └── romfs.bin
```

Eine funktionierende emuMMC und persönliche Bootprofile, DNS-Shield-Regeln und Einstellungen beibehalten. Das separate Konfigurationsbeispiel ist optional und wird beim Upgrade nicht über vorhandene Konfigurationen kopiert. Das manuelle Overlay legt keine Update-Transaktion an. Die öffentliche NEBULØX-Online-Installation bleibt gesperrt.

Die GitHub-Versionsabfrage dient dem Versionsvergleich. Für das öffentliche Upgrade das manuelle Paket verwenden. Bestehende SD-Inhalte, Benutzer, Spielstände und emuMMC beibehalten.

[Andere Sprache](INSTALLATION.en.md) · [Release v1.0.8](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)
