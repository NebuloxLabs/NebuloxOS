# FAQ und Fehlerbehebung

## Warum meldet c-ares „Nicht unterstützt“?

Prüfe die Systemversion. Die asynchrone Prüfung benötigt Firmware 23.0.0 oder neuer. Die Legacy-Prüfung ist davon getrennt.

## DNS-Prüfung bestanden, Download schlägt fehl. Was sollte ich prüfen?

Prüfe Datum und Uhrzeit in Hekate und in den Switch-Systemeinstellungen sowie die Zeitzone der Konsole. Die bestandene DNS-Prüfung bestätigt lediglich das Ergebnis der getesteten DNS-Abfragen. Eine falsche Uhr kann auch dann sichere Downloads beeinträchtigen.

### Wichtiger Hinweis zur Firmware-Kompatibilität

Für den vollständigen Funktionsumfang von NEBULØX Network Shield 2.0 wird Nintendo Switch Systemsoftware 23.0.0 oder neuer benötigt. Auf älterer Firmware fehlt die asynchrone c-ares-DNS-Prüfung. Bei einem Hardwaretest mit Firmware 19.0.0 startete HOME, die Legacy-DNS-Prüfung blockierte 35/35 und c-ares wurde korrekt als „Nicht unterstützt“ angezeigt. Unter Firmware 23.0.0 blockierten beide DNS-Prüfverfahren auf echter Hardware jeweils 35/35 der getesteten Nintendo-Domains. Wir empfehlen mindestens Firmware 23.0.0. Für zukünftige Firmware-Versionen liegt keine pauschale Funktionsbestätigung vor.

### Wichtig: Datum, Uhrzeit und Netzwerkschutz

Prüfe Datum und Uhrzeit sowohl in Hekate als auch in den Nintendo-Switch-Systemeinstellungen. Stelle dort auch die korrekte Zeitzone ein. Falsche Werte können HTTPS-Verbindungen und Zertifikatsprüfungen, Downloads für MissionControl und Overclocking, DNS-Schutzprüfungen, Network-Shield-Statusmeldungen und Update-Abfragen beeinträchtigen.

Auf echter Hardware funktionierten die beanstandeten Netzwerkfunktionen wieder, nachdem die Konsole von Firmware 21.2.0 auf 23.0.0 aktualisiert und das auf 2019 stehende Systemdatum korrigiert worden war. Die genaue interne Ursache der Network-Shield-Statusmeldung wurde nicht abschließend nachgewiesen. Prüfe bei Netzwerk- oder Downloadproblemen zuerst Firmware-Version, Datum, Uhrzeit und Zeitzone.
