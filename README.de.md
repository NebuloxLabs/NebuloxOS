[![NEBULØX OS 1.0.8 – Genesis Edition](docs/screenshots/genesis-banner-v1.0.8.svg)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)

# NEBULØX OS 1.0.8 – Genesis Edition

[English](README.md) · [![Release v1.0.8](https://img.shields.io/badge/Release-v1.0.8-2183bb)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)

NEBULØX OS ist ein kostenloses, unabhängiges Homebrew-Projekt für Nintendo Switch. Genesis Edition verbindet eine native HOME-Oberfläche mit 3D Coverflow, Glass Grid, sechs Charakter-Designs und einem eigenen Bootscreen mit Soundtrack.

**[Offizieller Release v1.0.8](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)** · [Installationsanleitung](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/INSTALLATION.de.md) · [SHA-256](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/SHA256SUMS.txt)

[Manuelles Overlay](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip)

**Installation:** Manuelles Overlay und Prüfsummen vom Release herunterladen. **Die öffentliche NEBULØX-Online-Installation bleibt gesperrt.**

## Neu in 1.0.8

- Drei- und vierteilige Versionsnummern mit numerischem Vergleich, Verarbeitung stabiler Tags und Downgrade-Schutz.
- Das System Update Center bündelt NEBULØX, Atmosphère, Hekate/Nyx, Overclocking und MissionControl. Freigegebene Komponentenupdates prüfen Kompatibilität und Dateihashes und sichern die betroffenen Dateien vor dem Austausch. Der Atmosphère-Offline-Helfer bearbeitet die Dateien außerhalb des laufenden Systems.
- Komponentenabfragen warten auf Netzwerkbereitschaft und wiederholen vorübergehend fehlgeschlagene Anfragen.
- HOME stellt bei der Rückkehr aus einem suspendierten Spiel das gewählte Theme wieder her. Beim Öffnen der Spieldetails und beim ersten Abwärtsschritt vom gewählten Cover auf HOME ist **Starten** fokussiert.
- Die Kaltstart-Fokusprüfung fragt Horizon ab, wenn der gespeicherte Hintergrundstatus veraltet sein kann. Die Hekate-/Nyx-Vorprüfung meldet eine package3-Abweichung und erhält die Integritätssperre.

## Funktionen

### Native HOME

uLaunch-basierter HOME-Ersatz mit Premium Cyber Glass, 3D Coverflow und Glass Grid. Controller und Touch, Handheld- und TV-Profile, Animationen und Menüeffekte. Eigener Bootscreen und Soundtrack, Schnellmenü, Favoriten, Spielsammlungen und Spielstatistik. Das Screenshot-Album zeigt vorhandene Aufnahmen.

### Character- und Theme-Engine

Sechs Charakter-Designs mit eigenen Motiven. Dazu kommen Blue, Eclipse, Aurora, Crimson und Galaxy. Die Oberfläche unterstützt eigene Hintergründe, Theme-Vorschau, transparente Glass-Effekte und einstellbare Animationen.

### Recovery und Updates

Signierte lokale HOME-Pakete mit ECDSA P-256, SHA-256, Versions- und Kompatibilitätsprüfung. Die Installation sichert das bisherige HOME und schreibt ein Transaktionsjournal. Vor HOME ausgeführte Recovery kann bei fehlender oder beschädigter HOME-Datei, unterbrochenem Austausch oder fehlender Bootbestätigung ein geprüftes Backup wiederherstellen. NebuloxBridge ist der Windows-Helfer für die getestete lokale Migration; NebuloxRecovery der Offline-Notfallhelfer. Diese Werkzeuge wurden im separaten Abnahmeablauf verwendet. Der öffentliche Release liefert das manuelle Overlay. Die GitHub-Versionsabfrage ist lesend. Online-Installation ist gesperrt.

### System Update Center

Installierte und verfügbare Komponentenversionen, Versionshinweise und freigegebene Updatepfade prüfen. Hekate/Nyx verwendet einen eigenen Pfad getrennt von Atmosphère. Die Installation ist auf verifizierte Konfigurationen beschränkt. Eine erkannte Version allein belegt nicht, dass die zugehörigen Startdateien auf der SD liegen.

### Network Shield 2.0

emuMMC-spezifische Hosts-Konfiguration für Atmosphère DNS-MITM. Legacy- und asynchrone c-ares-DNS-Prüfung, Konfigurationsprüfung, Schutzstatus, Diagnose, Ereignisprotokoll und Export. Auf Firmware 23.0.0 blockierten beide Verfahren jeweils 35/35 geprüfte Nintendo-Domains. Das misst die geprüften DNS-Pfade und Ziele. Verbindungen über andere Auflösungswege, direkte IP-Verbindungen und künftige Ziele sind dadurch nicht abgedeckt. Kein Schutzversprechen gegen Konto- oder Konsolensperren.

### Netzwerk und Systemeinstellungen

WLAN-Umgebungssuche, gespeicherte Profile, SSID-Gruppierung, Signalstärke, Verbindungsstatus und Netzwerkinformationen. Flugzeugmodus über Nintendo-Schnelleinstellungen. Numerische Datum- und Uhrzeiteingabe, Zeitautomatik, Zeitzonen, Audio, Controller, Systeminformationen sowie Firmware- und Atmosphère-Erkennung. Standby, Neustart und Ausschalten.

### Spielstandverwaltung

Spielstände sichern, wiederherstellen, gezielt löschen und lokal zwischen zwei Switch-Konsolen übertragen. Kopplung, verschlüsselte TLS-Übertragung, SHA-256-Integritätsprüfung und Fortschrittsanzeige. Bei der Wiederherstellung gelten die Titel-, Versions- und Zielprüfungen.

### Dateimanager und Galerie

SD-Verzeichnisse durchsuchen, Dateinamen und Größen prüfen sowie unterstützte Medien anzeigen. Der USB-Dateizugriff nutzt das separat bereitgestellte Haze, sofern verfügbar. Allgemeines Kopieren, Löschen und Installieren im internen Dateibrowser ist nicht verfügbar.

### Cheat System Utility

Import und Offline-Nutzung lokaler Cheat-Daten, Online-Suche, Zuordnung über Title-ID und Build-ID, Auswahl, Aktivierung und Deaktivierung mit gespeicherten Zuständen. Der Installationsworkflow erzeugt Atmosphère-kompatible Cheat-Dateien aus der bestätigten Auswahl.

### Homebrew und Mods

Homebrew auf der SD finden und starten. Integrierte Downloadpfade für unterstützte Komponenten. Lokale und online angebotene Mods für unterstützte Titel verwalten, prüfen und installieren. Verfügbarkeit hängt vom jeweiligen Modul und Kontext ab.

### Leistung und Zubehör

Overclocking verwalten und aktualisieren, Leistungsprofile konfigurieren, Temperaturen und verfügbare Lüfterwerte anzeigen und die Lüftersteuerung bedienen. MissionControl verwalten und aktualisieren. Kompatible Controller hängen vom installierten MissionControl-Stand ab.

### Benutzer und Kindersicherung

Lokale Benutzer erstellen sowie Spitznamen und Profilbilder über native Dialoge bearbeiten. PIN-geschützte Kindersicherung für ausgewählte Systembereiche und Funktionen, einschließlich optionaler Beschränkung der Spielstandlöschung. Sichere Benutzerlöschung bleibt ein Folgevorhaben.

### Weitere Systemwerkzeuge

System- und Speicherübersicht, Diagnosebericht und Rettungsmodus. NEBULØX-Einstellungen, Themes und Favoriten lassen sich separat sichern und wiederherstellen.

## Hardwareabnahme

Für 1.0.8 wurden signierte Versionsübergänge, Startbestätigung und Rücksicherung auf Testaufbauten, der freigegebene Komponentenstand, unterstützte Komponentenupdates und die HOME-Rückkehrkorrektur geprüft. Der private HTTPS-Test bestätigte Download, Installation und dauerhafte Startbestätigung. Die öffentliche NEBULØX-Online-Installation bleibt gesperrt. Release-Dateien und korrespondierende Quellen wurden per SHA-256 verifiziert.

## Hardware-Galerie

Archivierte Switch-Hardwareaufnahmen des 1.0.7.1-Testbuilds „Global Language Fix“. Die Aufnahmen zeigen die frühere Oberfläche. Persönliche Informationen wurden geschwärzt.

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

Das [manuelle Installationspaket](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip) setzt eine vorhandene funktionsfähige emuMMC voraus. Die [deutsche Installationsanleitung](docs/INSTALLATION.de.md) erklärt Erstinstallation und Aktualisierung. Firmware **23.0.0**, Atmosphère **1.12.3**, Hekate **6.5.6**, Nyx **1.9.5** und uLaunch **1.2.6** bilden den dokumentierten Referenzstand. Details stehen unter [Kompatibilität](COMPATIBILITY.de.md) und [Fehlerbehebung](FAQ.de.md).

[Korrespondierende Quellen zu 1.0.8](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-SOURCE.zip) · [Lizenzhinweise](docs/LIZENZHINWEISE.md) · [Medien und Credits](docs/screenshots/MEDIA.md)

Der ältere Quellstand im Repository ist in [SOURCE-SNAPSHOT.md](SOURCE-SNAPSHOT.md) dokumentiert. Die exakten Quellen des veröffentlichten 1.0.8-Builds liegen im korrespondierenden Quellarchiv.

## Release-Verlauf und Roadmap

[Changelog](CHANGELOG.de.md) · [Abgeschlossene Roadmap 1.0.8](docs/ROADMAP-1.0.8.de.md) · [Offene Vorhaben](docs/ROADMAP.de.md)

## Projekt und Credits

NEBULØX ist ein integrierter HOME-Ersatz mit eigener Oberfläche und Systemwerkzeugen. NebuloxLabs entwickelt die Oberfläche, Verwaltung und Recovery-Integration. uLaunch bildet die HOME-Grundlage. Atmosphère stellt unter anderem DNS-MITM bereit. Hekate und Nyx gehören zum getrennt bezogenen Boot- und Wartungsumfeld.

[uLaunch](https://github.com/XorTroll/uLaunch) · [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) · [Hekate / Nyx](https://github.com/CTCaer/hekate) · [libnx](https://github.com/switchbrew/libnx) · [SDL](https://github.com/libsdl-org/SDL)
