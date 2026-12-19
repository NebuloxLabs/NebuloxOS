# Kompatibilität

| Bereich | Referenz für 1.0.8 |
| --- | --- |
| System | emuMMC mit Switch-Firmware **23.0.0** |
| Laufzeit | Atmosphère **1.12.3** |
| Boot | Hekate **6.5.6** und Nyx **1.9.5** |
| HOME-Basis | uLaunch **1.2.6** mit mitgeliefertem HOME-/Recovery-Overlay |

Die [Installationsanleitung](docs/INSTALLATION.de.md) und die [Upstream-Nachweise](docs/UPSTREAM-BEZUG.tsv) gelten für diesen Referenzstand. Neuere Firmware oder andere Kombinationen brauchen eine eigene Prüfung.

**Komponentenupdates:** Die Anzeige eines kompatiblen Versionspaars belegt keine Dateiintegrität. Bei abweichendem oder nicht zur laufenden Atmosphère-Version passendem `package3` bleibt die Hekate-/Nyx-Installation gesperrt. Atmosphère erhält einen separaten Offline-Schritt für betroffene Startdateien.

**NEBULØX-Updates:** Öffentliche Installation über das manuelle Overlay. Die lesende GitHub-Versionsabfrage bleibt verfügbar; öffentliche Online-Installation bleibt gesperrt. Der private HTTPS-Test belegt keinen Online-Upgradepfad unveränderter öffentlicher Altversionen.

## Historische Hardwarebefunde

### Wichtiger Hinweis zur Firmware-Kompatibilität

Für den vollständigen Funktionsumfang von NEBULØX Network Shield 2.0 wird Nintendo Switch Systemsoftware 23.0.0 oder neuer benötigt. Auf älterer Firmware fehlt die asynchrone c-ares-DNS-Prüfung. Bei einem Hardwaretest mit Firmware 19.0.0 startete HOME, die Legacy-DNS-Prüfung blockierte 35/35 und c-ares wurde korrekt als „Nicht unterstützt“ angezeigt. Unter Firmware 23.0.0 blockierten beide DNS-Prüfverfahren auf echter Hardware jeweils 35/35 der getesteten Nintendo-Domains. Wir empfehlen mindestens Firmware 23.0.0. Für zukünftige Firmware-Versionen liegt keine pauschale Funktionsbestätigung vor.

### Wichtig: Datum, Uhrzeit und Netzwerkschutz

Prüfe Datum und Uhrzeit sowohl in Hekate als auch in den Nintendo-Switch-Systemeinstellungen. Stelle dort auch die korrekte Zeitzone ein. Falsche Werte können HTTPS-Verbindungen und Zertifikatsprüfungen, Downloads für MissionControl und Overclocking, DNS-Schutzprüfungen, Network-Shield-Statusmeldungen und Update-Abfragen beeinträchtigen.

Auf echter Hardware funktionierten die beanstandeten Netzwerkfunktionen wieder, nachdem die Konsole von Firmware 21.2.0 auf 23.0.0 aktualisiert und das auf 2019 stehende Systemdatum korrigiert worden war. Die genaue interne Ursache der Network-Shield-Statusmeldung wurde nicht abschließend nachgewiesen. Prüfe bei Netzwerk- oder Downloadproblemen zuerst Firmware-Version, Datum, Uhrzeit und Zeitzone.

### Hardwarebefund vom 12.12.2026 · Atmosphère 1.12.3

**HARDWARE-PASS für den Start.** NEBULØX OS 1.0.6 Genesis Edition startete auf der vorhandenen Test-microSD mit Atmosphère 1.12.3 und Nintendo Switch Firmware 23.0.0. Weitere Funktionen wurden für diese Kombination nicht bestätigt. Atmosphère 1.12.3 ist damit ein zusätzlich bestätigter Startfall. Für die dokumentierte Installationsbasis gilt weiterhin Atmosphère 1.12.2.
