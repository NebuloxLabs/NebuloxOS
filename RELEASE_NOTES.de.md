# NEBULØX OS 1.0.6 – Genesis Edition

### Wichtiger Hinweis zur Firmware-Kompatibilität

Für den vollständigen Funktionsumfang von NEBULØX Network Shield 2.0 wird Nintendo Switch Systemsoftware 23.0.0 oder neuer benötigt. Auf älterer Firmware fehlt die asynchrone c-ares-DNS-Prüfung. Bei einem Hardwaretest mit Firmware 19.0.0 startete HOME, die Legacy-DNS-Prüfung blockierte 35/35 und c-ares wurde korrekt als „Nicht unterstützt“ angezeigt. Unter Firmware 23.0.0 blockierten beide DNS-Prüfverfahren auf echter Hardware jeweils 35/35 der getesteten Nintendo-Domains. Wir empfehlen mindestens Firmware 23.0.0. Für zukünftige Firmware-Versionen liegt keine pauschale Funktionsbestätigung vor.

### Wichtig: Datum, Uhrzeit und Netzwerkschutz

Prüfe Datum und Uhrzeit sowohl in Hekate als auch in den Nintendo-Switch-Systemeinstellungen. Stelle dort auch die korrekte Zeitzone ein. Falsche Werte können HTTPS-Verbindungen und Zertifikatsprüfungen, Downloads für MissionControl und Overclocking, DNS-Schutzprüfungen, Network-Shield-Statusmeldungen und Update-Abfragen beeinträchtigen.

Auf echter Hardware funktionierten die beanstandeten Netzwerkfunktionen wieder, nachdem die Konsole von Firmware 21.2.0 auf 23.0.0 aktualisiert und das auf 2019 stehende Systemdatum korrigiert worden war. Die genaue interne Ursache der Network-Shield-Statusmeldung wurde nicht abschließend nachgewiesen. Prüfe bei Netzwerk- oder Downloadproblemen zuerst Firmware-Version, Datum, Uhrzeit und Zeitzone.

**Manuelle Ausgabe · Kandidat B · v1.0.6**

Genesis Edition bringt die sechs Charakter-Designs NØXI Pixel, NØXI 3D, LUMI Fantasy, VYRA Magic, KØBALT Cyber und PYRØ – Crimson Magic. Enthalten sind Native HOME, Speicherdatenverwaltung, Benutzer- und Zeiteinstellungen sowie Network Shield 2.0.

Direkter CLEAN-Erststart und manuelles UPGRADE wurden auf der Switch bestätigt. Das signierte lokale Update von 1.0.5, die manuelle Rücksicherung und die Ablehnung der beiden geprüften ungültigen Pakete waren ebenfalls erfolgreich. Der offizielle Online-Update-Kanal bleibt zurückgestellt.

Das 11-Dateien-Overlay auf einer vorbereiteten emuMMC mit den in der Installationsanleitung angegebenen Upstream-Versionen installieren. SHA-256-Prüfsummen kontrollieren. Das korrespondierende HOME-Quellarchiv und die Lizenzhinweise liegen dem Overlay bei.
