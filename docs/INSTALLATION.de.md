# NEBULØX OS 1.0.7.1 · Manuelle Installation

Dieses Sprachupdate setzt eine funktionierende **NEBULØX OS 1.0.7 Genesis Edition** voraus. Ein bereits privat getesteter Build von 1.0.7.1 kann auf dieselbe Weise ersetzt werden. Alle fünf Sprachen verwenden dasselbe Paket. Die Sprache lässt sich unter **Einstellungen → Sprache** auswählen.

1. Lade das **MANUAL-UPDATE.zip** und `SHA256SUMS.txt` herunter. Vergleiche unter Windows den SHA-256 des ZIPs mit dem Manifest. Verwende dazu `Get-FileHash -Algorithm SHA256 <Pfad-zur-ZIP>`.
2. Schalte die Switch vollständig aus. Verwende die bestehende SD-Installation und emuMMC. Schließe eine offene HOME-Update-Transaktion vorab über das zugehörige Verfahren ab.
3. Sichere `ulaunch/bin/uMenu/main` von der SD-Karte außerhalb dieses Pfads. Entpacke das ZIP und kopiere **nur** `ulaunch/bin/uMenu/main` an den gleichnamigen Pfad auf der SD-Karte. Vergleiche den SHA-256 der Datei mit `HOME.sha256`.
4. Starte die bisherige emuMMC und prüfe unter **Einstellungen → Systeminformationen**, dass Native HOME **1.0.7.1 – Genesis Edition** anzeigt. Die angezeigte Version der installierten Ressourcen kann unverändert bleiben.
5. Für die Rückkehr zur vorherigen Version schalte die Konsole vollständig aus und kopiere die gesicherte HOME-Datei zurück.

Der manuelle Austausch erzeugt keine signierte Transaktion und erfordert keine HOME-Startbestätigung. NPDM, RomFS und Recovery-uSystem bleiben Teil der vorhandenen 1.0.7-Installation. Die automatische Online-Installation bleibt gesperrt. Die GitHub-Versionsabfrage führt 1.0.7 weiterhin als »Latest«.
