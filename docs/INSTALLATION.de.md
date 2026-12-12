# NEBULØX OS 1.0.6 · Genesis Edition · Overlay B installieren

Das 11-Dateien-Overlay und der zugehörige HOME-Quellsatz gehören zum selben Release-Kandidaten. Vor der Installation den SHA-256 des ZIPs und anschließend die 11 Einträge gegen das Dateimanifest prüfen. Firmware 23.0.0 oder neuer ist für beide Network-Shield-DNS-Verfahren erforderlich.

## CLEAN auf einer funktionierenden Testkarte

1. Bestehende Karte und emuMMC sichern. Für die Neuinstallation eine separate Testkarte mit funktionsfähiger Test-emuMMC verwenden.
2. Hekate 6.5.5 / Nyx 1.9.5, Atmosphère 1.12.2 mit hbloader 2.4.5, hbmenu 3.6.1 und Haze sowie uLaunch 1.2.6 direkt von Upstream beziehen. Archiv-Hashes und Speicherorte stehen in [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv). Das optionale separate hbmenu-Archiv wird bei vorhandenem Atmosphère-Paket nicht benötigt.
3. Die versionsgenauen Upstream-Dateien installieren. Das originale Hekate-Payload unter `payload.bin` und `atmosphere/reboot_payload.bin` verwenden. `bootloader/update.bin` kommt unverändert aus dem Hekate-ZIP.
4. Vorhandene Startprofile und die emuMMC-Hostsdatei sichern. Die 11 Overlay-Dateien in das Wurzelverzeichnis der Karte kopieren. `main`, `main.npdm` und `romfs.bin` stammen dabei aus demselben Overlay.
5. Test-emuMMC starten. HOME muss den SHA-256 `bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a` haben.

## UPGRADE und Rücksicherung

Auf einer Sicherung des vorgesehenen Ausgangsstands arbeiten. Profile, Avatare, Einstellungen und Spielstände vor und nach dem Upgrade prüfen. Für ein bereits passendes Upstream-Setup das Overlay wie in Schritt 4 anwenden. Bei einem Fehler vollständig ausschalten und den gesicherten Kartenstand wiederherstellen. Der im Komplettpaket optionale USB-Begleiter ist in dieser Overlay-Variante nicht enthalten.
