[![NEBULØX OS 1.0.7 – Genesis Edition](docs/screenshots/genesis-banner-v1.0.7.svg)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)

# NEBULØX OS 1.0.7 – Genesis Edition

[English](README.md)

NEBULØX OS ist ein kostenloses, unabhängiges Homebrew-Projekt für Nintendo Switch. Genesis Edition verbindet eine native HOME-Oberfläche mit 3D Coverflow, Glass Grid, sechs Charakter-Designs und einem eigenen Bootscreen mit Soundtrack.

**[Offizieller Release v1.0.7](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)** · [Installationsanleitung](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/INSTALLATION.de.md) · [SHA-256](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/SHA256SUMS.txt)

## Highlights in 1.0.7

- **HOME-Recovery vor der Oberfläche.** Das Transaktionsjournal und SHA-256-Prüfungen ermöglichen die automatische Rücksicherung eines gesicherten HOME. Der signierte lokale Übergang von Genesis 1.0.6 B, die manuelle Startbestätigung und der automatische Rollback wurden auf Switch-Hardware bestätigt.
- **Übersichtlichere WLAN-Suche.** Kompatible Einträge mit gleicher SSID erscheinen zusammen. Die Liste zeigt Verbindungsstatus und Signalstärke. Der Flugzeugmodus ist über die nativen Nintendo-Schnelleinstellungen im Netzwerkmenü erreichbar.
- **Datum, Uhrzeit und Bedienung.** Numerische Eingabe, Zeitzonenauswahl und native Zeitautomatik. 1.0.7 verbessert außerdem Fokusnavigation, UTF-8-Darstellung und Update-Oberfläche.
- **Verwaltung direkt im HOME.** Spielstände sichern, wiederherstellen, übertragen und gezielt löschen. Benutzer erstellen, Namen und Avatare bearbeiten und Kindersicherung nutzen. Homebrew, Dateimanager, Cheat-System, MissionControl, Overclocking und Lüftersteuerung sind ebenfalls integriert.

## Hardware-Galerie

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/airplane-mode.jpg"><img src="docs/screenshots/airplane-mode.jpg" alt="Flugzeugmodus im Netzwerkmenü" width="420"></a><br><strong>Flugzeugmodus im Netzwerkmenü</strong><br>Aufnahme aus der 1.0.7-Hardwareabnahme.</td>
    <td width="50%"><a href="docs/screenshots/system-information.jpg"><img src="docs/screenshots/system-information.jpg" alt="Systeminformationen" width="420"></a><br><strong>Systeminformationen</strong><br>Native HOME 1.0.7 auf Switch-Firmware 23.0.0.</td>
  </tr>
</table>

### Historische Hardwareaufnahmen

Frühere Entwicklungsstände der lokalen Update-Oberfläche.

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/historical-signature-check.jpg"><img src="docs/screenshots/historical-signature-check.jpg" alt="Signatur- und SHA-256-Prüfung" width="420"></a><br><strong>Signatur- und SHA-256-Prüfung</strong><br>Archivaufnahme von 1.0.5 vor dem lokalen Testupdate.</td>
    <td width="50%"><a href="docs/screenshots/historical-update-restart.jpg"><img src="docs/screenshots/historical-update-restart.jpg" alt="Start nach lokalem Testupdate" width="420"></a><br><strong>Start nach lokalem Testupdate</strong><br>Archivaufnahme von 1.0.6-TEST.</td>
  </tr>
</table>

## Sechs Charakter-Designs

Originalgrafiken aus der Genesis Edition. Ein Klick öffnet das jeweilige Motiv in voller Größe.

<table>
  <tr>
    <td width="33%"><a href="docs/screenshots/noxi-pixel.jpg"><img src="docs/screenshots/noxi-pixel.jpg" alt="NØXI Pixel" width="280"></a><br><strong>NØXI Pixel</strong><br>Kristalle und schwebende Inseln im Pixelstil.</td>
    <td width="33%"><a href="docs/screenshots/noxi-3d.jpg"><img src="docs/screenshots/noxi-3d.jpg" alt="NØXI 3D" width="280"></a><br><strong>NØXI 3D</strong><br>Ein sonniges Flusstal mit schwebenden Inseln.</td>
    <td width="33%"><a href="docs/screenshots/lumi-fantasy.jpg"><img src="docs/screenshots/lumi-fantasy.jpg" alt="LUMI Fantasy" width="280"></a><br><strong>LUMI Fantasy</strong><br>Eine grüne Fantasiewelt mit leuchtenden Kristallen.</td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/screenshots/vyra-magic.jpg"><img src="docs/screenshots/vyra-magic.jpg" alt="VYRA Magic" width="280"></a><br><strong>VYRA Magic</strong><br>Violetter Mondschein und leuchtende Schmetterlinge.</td>
    <td width="33%"><a href="docs/screenshots/kobalt-cyber.jpg"><img src="docs/screenshots/kobalt-cyber.jpg" alt="KØBALT Cyber" width="280"></a><br><strong>KØBALT Cyber</strong><br>Blaue Hightech-Ausrüstung unter einem Sternenhimmel.</td>
    <td width="33%"><a href="docs/screenshots/pyro-crimson-magic.jpg"><img src="docs/screenshots/pyro-crimson-magic.jpg" alt="PYRØ – Crimson Magic" width="280"></a><br><strong>PYRØ – Crimson Magic</strong><br>Ein roter Magiehimmel mit glühenden Kristallen.</td>
  </tr>
</table>

## Installation und Kompatibilität

Das [manuelle Installationspaket](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/NEBULOX-OS-1.0.7-GENESIS-OVERLAY.zip) ist für eine vorbereitete emuMMC mit Hekate und Atmosphère vorgesehen. Die [deutsche Installationsanleitung](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/INSTALLATION.de.md) beschreibt die Voraussetzungen und die separat bezogenen Komponenten. Das [korrespondierende Quellarchiv](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/NEBULOX-OS-1.0.7-GENESIS-QUELLEN.zip) und die [Lizenzhinweise](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/LIZENZHINWEISE.md) liegen beim Release.

Für den vollständigen Funktionsumfang von Network Shield 2.0 mit asynchroner c-ares-DNS-Prüfung ist Nintendo Switch Systemsoftware **23.0.0 oder neuer** erforderlich. Legacy-DNS ist auch auf älterer Firmware nutzbar. Auf Firmware 23.0.0 blockierten beide Prüfverfahren jeweils 35/35 der getesteten Nintendo-Domains. Das Ergebnis gilt für den getesteten Stand. Prüfe bei Netzwerk- oder Downloadproblemen Firmware, Datum, Uhrzeit und Zeitzone in Hekate und den Systemeinstellungen.

Die GitHub-Versionsabfrage ist lesend. **Die Online-Installation bleibt bis zur separaten Abnahme gesperrt.** Hinweise zum sporadischen Bootlogo-Hänger stehen in den [Release Notes](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7).

[Medien und Credits](docs/screenshots/MEDIA.md)
