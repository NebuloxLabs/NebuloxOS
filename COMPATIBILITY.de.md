[English](./COMPATIBILITY.md) · [Deutsch](./COMPATIBILITY.de.md) · [Übersicht](README.de.md)

# Kompatibilität, Grenzen und Hardwareabnahme

## Referenz und Voraussetzungen

Das Paket richtet sich an CFW-fähige Switch-Konsolen mit emuMMC. Enthalten sind Atmosphère 1.12.2, Hekate 6.5.5 / Nyx 1.9.5 und die uLaunch-1.2.6-Laufzeit. Frühere Hardwareläufe umfassten Konsolen mit Modchip und Payload-Start, unter anderem mit HOS 23.0.0 und 23.5.0. Daraus folgt keine Freigabe für alle Modelle oder Firmwareversionen.

## Dokumentierte Hardwareergebnisse

Frühere Builds bestätigten den Native-HOME-Start auf zwei Konsolen, GameCard-Start, 35/35 DNS-Sperren in beiden geprüften Resolverpfaden, lokalen Speicherdatentransfer mit geprüftem Posteingang, Touch-Coverflow sowie Live-Cheats für die dokumentierten Spiele. Der separate Installer aktualisierte am 4. Dezember 2026 von 1.0.5 auf 1.0.6-TEST und erhielt das Theme.

## Exakter Genesis-Kandidat

Die PC-Prüfung umfasst den ARM64-Build, geschützte Assets und das passende Kopier-Upgrade samt Rückfall. Neuinstallation, Hekate-Splash und Stock-Start dieses exakten Builds sowie der permanente lokale und offizielle Online-Updatepfad auf Switch bleiben **Hardware-UNTESTED**.

## Bekannte Einschränkungen

- Network Shield filtert DNS. Nintendos Verbindungstest kann fehlschlagen, während erlaubte HTTPS-Abrufe funktionieren. Systemweite Isolierung und Schutz vor Sperren sind damit nicht bestätigt.
- Sensoren, sys-clk, MissionControl und Live-Cheats setzen unterstützte Hardware oder Dienste voraus. Nintendos WLAN-Applet bleibt ein Rückfallweg.
- TV-Underscan hängt von System und Bildschirm ab. Eine sofortige Skalierung in sämtlicher Software ist nicht bestätigt.
- Die Kindersicherung umfasst ausgewählte NEBULØX-Aktionen. Der Updater installiert kein Atmosphère, keine Firmware, Spiele oder beliebige ZIPs.
