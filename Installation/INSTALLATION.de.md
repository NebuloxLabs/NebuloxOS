# NEBULØX OS 1.0.6 · Genesis Edition · Overlay B installieren

### Wichtiger Hinweis zur Firmware-Kompatibilität

Für den vollständigen Funktionsumfang von NEBULØX Network Shield 2.0 wird Nintendo Switch Systemsoftware 23.0.0 oder neuer benötigt. Auf älterer Firmware fehlt die asynchrone c-ares-DNS-Prüfung. Bei einem Hardwaretest mit Firmware 19.0.0 startete HOME, die Legacy-DNS-Prüfung blockierte 35/35 und c-ares wurde korrekt als „Nicht unterstützt“ angezeigt. Unter Firmware 23.0.0 blockierten beide DNS-Prüfverfahren auf echter Hardware jeweils 35/35 der getesteten Nintendo-Domains. Wir empfehlen mindestens Firmware 23.0.0. Für zukünftige Firmware-Versionen liegt keine pauschale Funktionsbestätigung vor.

### Wichtig: Datum, Uhrzeit und Netzwerkschutz

Prüfe Datum und Uhrzeit sowohl in Hekate als auch in den Nintendo-Switch-Systemeinstellungen. Stelle dort auch die korrekte Zeitzone ein. Falsche Werte können HTTPS-Verbindungen und Zertifikatsprüfungen, Downloads für MissionControl und Overclocking, DNS-Schutzprüfungen, Network-Shield-Statusmeldungen und Update-Abfragen beeinträchtigen.

Auf echter Hardware funktionierten die beanstandeten Netzwerkfunktionen wieder, nachdem die Konsole von Firmware 21.2.0 auf 23.0.0 aktualisiert und das auf 2019 stehende Systemdatum korrigiert worden war. Die genaue interne Ursache der Network-Shield-Statusmeldung wurde nicht abschließend nachgewiesen. Prüfe bei Netzwerk- oder Downloadproblemen zuerst Firmware-Version, Datum, Uhrzeit und Zeitzone.

Das 11-Dateien-Overlay und der zugehörige HOME-Quellsatz gehören zum selben Release-Kandidaten. Vor der Installation den SHA-256 des ZIPs und anschließend die 11 Einträge gegen das Dateimanifest prüfen.

## CLEAN auf einer funktionierenden Testkarte

1. Bestehende Karte und emuMMC sichern. Für die Neuinstallation eine separate Testkarte mit funktionsfähiger Test-emuMMC verwenden.
2. Hekate 6.5.5 / Nyx 1.9.5, Atmosphère 1.12.2 mit hbloader 2.4.5, hbmenu 3.6.1 und Haze sowie uLaunch 1.2.6 direkt von Upstream beziehen. Archiv-Hashes und Speicherorte stehen in [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv). Das optionale separate hbmenu-Archiv wird bei vorhandenem Atmosphère-Paket nicht benötigt.
3. Die versionsgenauen Upstream-Dateien installieren. Das originale Hekate-Payload unter `payload.bin` und `atmosphere/reboot_payload.bin` verwenden. `bootloader/update.bin` kommt unverändert aus dem Hekate-ZIP.
4. Vorhandene Startprofile und die emuMMC-Hostsdatei sichern. Die 11 Overlay-Dateien in das Wurzelverzeichnis der Karte kopieren. `main`, `main.npdm` und `romfs.bin` stammen dabei aus demselben Overlay.
5. Test-emuMMC starten. HOME muss den SHA-256 `bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a` haben.

## UPGRADE und Rücksicherung

Auf einer Sicherung des vorgesehenen Ausgangsstands arbeiten. Profile, Avatare, Einstellungen und Spielstände vor und nach dem Upgrade prüfen. Für ein bereits passendes Upstream-Setup das Overlay wie in Schritt 4 anwenden. Bei einem Fehler vollständig ausschalten und den gesicherten Kartenstand wiederherstellen. Der im Komplettpaket optionale USB-Begleiter ist in dieser Overlay-Variante nicht enthalten.
