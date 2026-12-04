[English](./GUIDE.md) · [Deutsch](./GUIDE.de.md) · [Übersicht](README.de.md)

# Installation und Updates

## Vorbereitung

Erforderlich sind eine funktionsfähige kompatible Switch-Umgebung, der Hekate-Startweg und eine eingerichtete emuMMC auf microSD. Konsole ausschalten und Karte sowie emuMMC sichern. Sobald der Release verfügbar ist, den Paket-SHA-256 mit dem veröffentlichten Manifest vergleichen.

## Neuinstallation

Das Komplettpaket in das Stammverzeichnis einer separaten Testkarte entpacken. In Hekate → Launch **NEBULOX OS 1.0.5 Genesis Edition - emuMMC** wählen. **Nintendo OFW - sysMMC** ist der getrennte Stock-Eintrag. Network Shield in emuMMC prüfen.

## Bestehende Installation und Rückfall

Bei ausgeschalteter Konsole die drei HOME-Dateien gemeinsam sichern und ersetzen: `ulaunch/bin/uMenu/main`, `main.npdm` und `romfs.bin`. Das separate Bootprofil-Paket ist für die Standardkonfiguration vorgesehen. Bei eigenen Profilen nur den Namen der vorhandenen emuMMC-Sektion ändern und deren Werte beibehalten. Zum Rückfall die passenden Sicherungen zurückkopieren.

## Signierte Updates

Unter Einstellungen → Updates die offizielle Quelle prüfen oder die automatische Suche abschalten. Für ein offizielles lokales Update `NEBULOX-UPDATE.nbxu` in `NEBULOX/updates/` ablegen und die lokale Prüfung wählen. Online-Angebote zeigen signierte Hinweise und die Paketgröße. Der Manager prüft Ausgangsversion, HOME-Begleitdateien, Signatur und SHA-256 und verlangt eine ausdrückliche Bestätigung. Nach der Installation neu starten. Die Downloadbereinigung ist optional, Vorauswahl ist Nein.

## Unterbrochenes Update

Bei ungelösten Fehlern ausschalten und die verifizierte vorherige HOME-Datei aus `NEBULOX/install-backups/` oder dem passenden Rollback-ZIP wiederherstellen. Vor dem Aufheben einer offenen Transaktion die Rückfallhinweise in der Sicherung befolgen. Der Manager aktualisiert ausschließlich unterstützte Native-HOME-Nutzlasten.
