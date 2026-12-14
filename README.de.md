[![NEBULØX OS 1.0.7 – Genesis Edition](docs/screenshots/genesis-banner-v1.0.7.svg)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)

# NEBULØX OS 1.0.7 – Genesis Edition

[English](README.md)

NEBULØX OS ist ein kostenloses, unabhängiges Homebrew-Projekt für Nintendo Switch. Genesis Edition verbindet eine native HOME-Oberfläche mit 3D Coverflow, Glass Grid, sechs Charakter-Designs und einem eigenen Bootscreen mit Soundtrack.

**[Offizieller Release v1.0.7](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)** · [Installationsanleitung](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/INSTALLATION.de.md) · [SHA-256](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/SHA256SUMS.txt)

## Funktionen in 1.0.7

### Native HOME

uLaunch-basierter HOME-Ersatz mit Premium Cyber Glass, 3D Coverflow und Glass Grid. Controller und Touch, Handheld- und TV-Profile, Animationen und Menüeffekte. Eigener Bootscreen und Soundtrack, Schnellmenü, Favoriten, Spielsammlungen und Spielstatistik. Das Screenshot-Album zeigt vorhandene Aufnahmen.

### Character- und Theme-Engine

Sechs Charakter-Designs mit eigenen Motiven. Dazu kommen Blue, Eclipse, Aurora, Crimson und Galaxy. Die Oberfläche unterstützt eigene Hintergründe, Theme-Vorschau, transparente Glass-Effekte und einstellbare Animationen.

### Recovery und Updates

Signierte lokale HOME-Pakete mit ECDSA P-256, SHA-256, Versions- und Kompatibilitätsprüfung. Die Installation sichert das bisherige HOME und schreibt ein Transaktionsjournal. Vor HOME ausgeführte Recovery kann bei fehlender oder beschädigter HOME-Datei, unterbrochenem Austausch oder fehlender Bootbestätigung ein geprüftes Backup wiederherstellen. NebuloxBridge ist der Windows-Helfer für die getestete lokale Migration; NebuloxRecovery der Offline-Notfallhelfer. Diese Werkzeuge gehören zum privaten Abnahmeablauf. Die GitHub-Versionsabfrage ist lesend. Online-Installation ist gesperrt.

### Network Shield 2.0

emuMMC-spezifische Hosts-Konfiguration für Atmosphère DNS-MITM. Legacy- und asynchrone c-ares-DNS-Prüfung, Konfigurationsprüfung, Schutzstatus, Diagnose, Ereignisprotokoll und Export. Auf Firmware 23.0.0 blockierten beide Verfahren jeweils 35/35 geprüfte Nintendo-Domains. Das misst die geprüften DNS-Pfade und Ziele. Verbindungen über andere Auflösungswege, direkte IP-Verbindungen und künftige Ziele sind dadurch nicht abgedeckt. Kein Schutzversprechen gegen Konto- oder Konsolensperren.

### Netzwerk und Systemeinstellungen

WLAN-Umgebungssuche, gespeicherte Profile, SSID-Gruppierung, Signalstärke, Verbindungsstatus und Netzwerkinformationen. Flugzeugmodus über Nintendo-Schnelleinstellungen. Numerische Datum- und Uhrzeiteingabe, Zeitautomatik, Zeitzonen, Audio, Controller, Systeminformationen sowie Firmware- und Atmosphère-Erkennung. Standby, Neustart und Ausschalten.

### Spielstandverwaltung

Spielstände sichern, wiederherstellen, gezielt löschen und lokal zwischen zwei Switch-Konsolen übertragen. Kopplung, verschlüsselte TLS-Übertragung, SHA-256-Integritätsprüfung und Fortschrittsanzeige. Bei der Wiederherstellung gelten die Titel-, Versions- und Zielprüfungen.

### Dateimanager und Galerie

SD-Verzeichnisse durchsuchen, Dateinamen und Größen prüfen sowie unterstützte Medien anzeigen. Der USB-Dateizugriff nutzt das separat bereitgestellte Haze, sofern verfügbar. Allgemeines Kopieren, Löschen und Installieren im internen Dateibrowser ist in 1.0.7 nicht verfügbar.

### Cheat System Utility

Import und Offline-Nutzung lokaler Cheat-Daten, Online-Suche, Zuordnung über Title-ID und Build-ID, Auswahl, Aktivierung und Deaktivierung mit gespeicherten Zuständen. Der Installationsworkflow erzeugt Atmosphère-kompatible Cheat-Dateien aus der bestätigten Auswahl.

### Homebrew und Mods

Homebrew auf der SD finden und starten. Integrierte Downloadpfade für unterstützte Komponenten. Lokale und online angebotene Mods für unterstützte Titel verwalten, prüfen und installieren. Verfügbarkeit hängt vom jeweiligen Modul und Kontext ab.

### Leistung und Zubehör

Overclocking verwalten und aktualisieren, Leistungsprofile konfigurieren, Temperaturen und verfügbare Lüfterwerte anzeigen und die Lüftersteuerung bedienen. MissionControl verwalten und aktualisieren. Kompatible Controller hängen vom installierten MissionControl-Stand ab.

### Benutzer und Kindersicherung

Lokale Benutzer erstellen sowie Spitznamen und Profilbilder über native Dialoge bearbeiten. PIN-geschützte Kindersicherung für ausgewählte Systembereiche und Funktionen, einschließlich optionaler Beschränkung der Spielstandlöschung. Benutzerlöschung ist für 1.0.8 geplant.

### Weitere Systemwerkzeuge

System- und Speicherübersicht, Diagnosebericht und Rettungsmodus. NEBULØX-Einstellungen, Themes und Favoriten lassen sich separat sichern und wiederherstellen.

## Hardwareabnahme

Bestätigt auf Switch-Hardware sind unter anderem HOME-Wiederherstellung bei fehlender oder beschädigter Datei, unterbrochenem Dateiaustausch und fehlender Startbestätigung, die sichere Ablehnung beschädigter Backups und unlesbarer Journale sowie der signierte lokale Übergang mit dauerhaftem Abschluss. WLAN-Gruppierung und die Persistenz von Datum und Flugzeugmodus nach Neustart wurden ebenfalls bestätigt. Freigabedateien, korrespondierende Quellen und Lizenznachweise wurden per SHA-256 geprüft. Hardware, Host- und Buildtests werden getrennt dokumentiert.

## Hardware-Galerie

Hardwareaufnahmen von einer Nintendo Switch mit dem privaten Testbuild **NEBULØX OS 1.0.7.1 – Global Language Fix**. Persönliche Informationen wurden geschwärzt.

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/de/01-design-und-darstellung.png"><img src="docs/screenshots/de/01-design-und-darstellung.png" alt="Design und Darstellung" width="420"></a><br><strong>Design und Darstellung</strong><br>Theme Center, sechs Charakter-Designs und Anzeigeoptionen.</td>
    <td width="50%"><a href="docs/screenshots/de/04-sprache.png"><img src="docs/screenshots/de/04-sprache.png" alt="Sprachauswahl" width="420"></a><br><strong>Sprachauswahl</strong><br>Deutsch, Englisch, Spanisch, Polnisch und Russisch für die Oberfläche.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/de/03-netzwerk.png"><img src="docs/screenshots/de/03-netzwerk.png" alt="Netzwerk" width="420"></a><br><strong>Netzwerk</strong><br>WLAN-Einstellungen, Flugzeugmodus über die Nintendo-Schnelleinstellungen und Zugang zu Network Shield.</td>
    <td width="50%"><a href="docs/screenshots/de/07-benutzer.png"><img src="docs/screenshots/de/07-benutzer.png" alt="Benutzer" width="420"></a><br><strong>Benutzer</strong><br>Lokale Benutzer anlegen und bearbeiten. Namen und Profilbilder sind geschwärzt.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/de/05-datenverwaltung.png"><img src="docs/screenshots/de/05-datenverwaltung.png" alt="Datenverwaltung" width="420"></a><br><strong>Datenverwaltung</strong><br>Speicherdaten sichern, wiederherstellen und übertragen. Der Transferverlauf ist separat aufrufbar.</td>
    <td width="50%"><a href="docs/screenshots/de/09-updates.png"><img src="docs/screenshots/de/09-updates.png" alt="Updates" width="420"></a><br><strong>Updates</strong><br>Versionsabfrage und lokale Update-Prüfung. Die Online-Installation ist gesperrt.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/de/15-controller-center.png"><img src="docs/screenshots/de/15-controller-center.png" alt="Controller Center" width="420"></a><br><strong>Controller Center</strong><br>MissionControl-Status und Controller-Verwaltung.</td>
    <td width="50%"><a href="docs/screenshots/de/10-systeminformationen.png"><img src="docs/screenshots/de/10-systeminformationen.png" alt="Systeminformationen" width="420"></a><br><strong>Systeminformationen</strong><br>Native HOME, Firmware und installierte Ressourcen auf der Testkonsole.</td>
  </tr>
</table>

[Alle 21 deutschen Hardwareaufnahmen ansehen](docs/screenshots/de/README.md)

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

## Roadmap für 1.0.8

[Geplante Arbeiten](docs/ROADMAP-1.0.8.de.md).

## Projekt und Credits

NEBULØX ist ein integrierter HOME-Ersatz mit eigener Oberfläche und Systemwerkzeugen. NebuloxLabs entwickelt die Oberfläche, Verwaltung und Recovery-Integration. uLaunch bildet die HOME-Grundlage. Atmosphère stellt unter anderem DNS-MITM bereit. Hekate und Nyx gehören zum getrennt bezogenen Boot- und Wartungsumfeld.

[uLaunch](https://github.com/XorTroll/uLaunch) · [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) · [Hekate / Nyx](https://github.com/CTCaer/hekate) · [libnx](https://github.com/switchbrew/libnx) · [SDL](https://github.com/libsdl-org/SDL)
