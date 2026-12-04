# Character Edition im Theme Center · NEBULØX OS 1.0.5 Genesis Edition

Created by NebuloxLabs. Interner Hardware-Teststand auf Basis von 1.0.4 (`b8c325a`).

## Bedienung

**Einstellungen → Design & Darstellung → Theme Center** öffnen. Standardmäßig erscheinen NØXI Pixel, NØXI 3D, LUMI, VYRA und KØBALT mit ihren Motiven und Kachelformen. **NEBULØX Original Design** zeigt die fünf klassischen Designs. Von dort führt **Character Edition** zurück. Die aktuell verwendete Gestaltung ist mit **Aktiv** markiert.

Eine Kachel öffnet die HOME-Vorschau. **Design übernehmen** lädt und speichert das Design ohne Neustart. **Standarddesign wiederherstellen** wechselt zu Blue Original. **B** oder **Abbrechen** kehrt zur Kachel zurück. Kategorienwechsel und Vorschau verändern die gespeicherte Auswahl erst beim Übernehmen. Die TV-Bildgrößenanpassung steht separat in der Titelzeile.

| Charakter | Gestaltung |
| --- | --- |
| NØXI Pixel | Gestufte Ecken, gerasterte Symbole, segmentierte Balken, Limette und Gelb |
| NØXI 3D | Stark gerundete, plastisch schattierte Flächen, weiche Lichtkanten, Cremeweiß |
| VYRA | Kristallfacetten, violette Transparenz, magentafarbene Reflexionen |
| KØBALT | Flache Metallkanten, technische Icon-Rahmen, cyanfarbener Lichtstreifen |
| LUMI | Organisch gerundetes Petrolglas, Mint und goldfarbene Reflexionen |

Die Charakterpaletten und -materialien laufen über die gemeinsame Grafikschicht für HOME, Detailansicht, Schnellmenü, Systemtools, Einstellungen, Dialoge und die gemeinsam genutzten Bedienelemente. Semantische Farben wie Fehlerrot bleiben lesbar. Coverflow, Bedienpfade und die geschützte Bootsequenz bleiben aus 1.0.4 erhalten. Externe Programme behalten ihre eigene Darstellung.

Die Auswahldatei bleibt im vorgesehenen NEBULØX-Konfigurationspfad. Die fünf bisherigen Themes behalten Assets, Hintergründe und ihre Einstellungsoberfläche. Aktive Charakter-Themes verwenden ihr fest zugeordnetes Motiv und wechseln beim Einsatz eines Legacy-Themes wieder zu dessen bisheriger Wallpaper-Logik. Die Benutzereinstellungen für eigene Bilder bleiben erhalten. Charakterdetails lesen bei Bedarf aus dem gemeinsamen Vorschauatlas. Die eigentliche Hintergrundtextur und ihr Blur werden jeweils beim Theme-Wechsel geladen. Beim Verlassen des Character-Bereichs werden sein Atlas und die Kacheloberflächen freigegeben. Die vorhandenen Regler für Hintergrundanimationen und Anzeigeprofil steuern die Character-Effekte. Die neuen Partikel sind auf höchstens acht einfache Elemente begrenzt.

## Installation und Rückfall

- Auf einer **separaten Test-SD** mit NEBULØX 1.0.4 die Dateien aus dem Upgrade in dieselben Pfade kopieren. `ulaunch/bin/uMenu/main`, `main.npdm` und `romfs.bin` gehören zusammen.
- Für eine frische Testkarte kann das vollständige SD-TEST-ZIP als Basis kopiert werden. emuMMC muss wie beim bisherigen 1.0.4-Paket bereits eingerichtet oder getrennt angelegt werden.
- Vor der ersten Aktivierung auf einer Testkarte die bestehende `NEBULOX/config/theme-v1.cfg` sichern, falls die vorherige Auswahl später wiederhergestellt werden soll. Bei manuell betriebenem Legacy-Datenlayout gilt der entsprechende bestehende Theme-Pfad.
- Für den Rückfall auf 1.0.4 zuerst ein altes Design oder Blue Original auswählen und danach die drei Dateien aus dem Rollback-ZIP einsetzen. Eine für 1.0.5 gespeicherte Character-Auswahl ist 1.0.4 unbekannt. Dieser Stand startet in diesem Fall mit Blue Original.

## Tests

- **Hosttest:** alle fünf alten und alle fünf neuen Themes geladen, gespeichert und in einem neuen Theme-Engine-Objekt wiederhergestellt. Das gerenderte Blue-Original-Referenzbild stimmt pixelgenau mit 1.0.4 überein.
- **Hosttest:** fehlende und beschädigte Charakterbilder, Vorschau-Lebensdauer, Standarddesign-Wiederherstellung, 3D-Coverflow-Posen und Hitboxen.
- **Switch UNTESTED:** jede Kombination aus Theme, Handheld und Dock. Echtzeitwechsel, D-Pad, Stick, Touch, Fokus, Dialoge, lange Übersetzungen, Rückkehr aus Homebrew und Standby, Persistenz nach Neustart. RAM und Bildrate pro Theme unter den gleichen Bedingungen mit 1.0.4 vergleichen. Bildschirmgrößenanpassung separat prüfen, da ihre systemweite Bildwirkung aus 1.0.4 noch offen ist.
- **Switch UNTESTED:** die vorangegangene Hardwareabnahme von 1.0.4 bleibt historischer Teststand. Vor öffentlicher Freigabe Kernfunktionen einschließlich Cheats, Network Shield, WLAN, Spielstandtransfer und Update Manager auf dem neuen Build prüfen.

[Herkunft und Prüfsummen der Bildressourcen](ASSET_MANIFEST.md)

## Hardwarebefund und Nachtest · 03.12.2026

**Vorgänger e9186c2 auf echter Switch (Benutzermeldung):** Alle fünf Charakter-Designs wurden erfolgreich dargestellt. Die Überschrift wurde durch „Character Edition“ verdeckt. In der thematisierten HOME-Ansicht fehlte der Spielkartenhinweis und beim Laden fehlte das Akkusymbol für den Ladezustand.

**Layout-Build · Hardware-UNTESTED**

1. Design & Darstellung öffnen. Überschrift, separaten TV-Punkt und beide Beschriftungen am Theme Center prüfen. Die fünf Charaktere stehen in der gewünschten Reihenfolge. Sprachvarianten in DE, EN, ES, PL und RU kontrollieren.
2. Zwischen Original und Character wechseln. Das aktive Design muss erhalten bleiben. Vorschau mit B verlassen. Mit Steuerkreuz, Analogstick und Touch alle fünf Kacheln ansteuern. Ein Design übernehmen, das Aktiv-Kennzeichen und den Neustart prüfen.
3. In HOME einen Titel wählen, der seine Spielkarte benötigt. Eingesteckte und entnommene Karte prüfen. Bei einem digitalen Titel darf kein Spielkartenhinweis erscheinen.
4. Netzteil an- und abstecken. Beim tatsächlich ladenden Akku erscheint ein Blitz neben der Prozentanzeige. Bei bereits vollem Akku oder unbestätigter Ladeabfrage kann der Blitz fehlen. Die aktuelle Abfrage und der Nachtest stehen in [Ladeanzeige und Theme-Center-Fokus](BATTERY_CHARGE.md).
5. Auf einem hellen Charakterhintergrund die unteren Hinweise prüfen. Die Schutztests für den Bootscreen und das Rollback bleiben Teil der Softwareprüfung.

Für dieses Layout-Upgrade auf einer Test-SD die zusammengehörigen Dateien aus dem Upgrade-ZIP kopieren. Das Layout-Rollback stellt den vorherigen **1.0.5-Character-Build** wieder her.
