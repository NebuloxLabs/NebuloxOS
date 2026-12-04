# NEBULØX OS 1.0.5 · Genesis Edition · Update Manager

## Auf der Switch

Unter **Einstellungen → Updates** lässt sich automatisch oder manuell nach Updates suchen. Die feste Quelle ist [NebuloxLabs/NebuloxOS](https://github.com/NebuloxLabs/NebuloxOS/releases). Automatisch wird bei verfügbarer Verbindung auf HOME geprüft. Nach einer abgeschlossenen Anfrage warten weitere automatische Prüfungen sechs Stunden, bei Abruffehlern 15 Minuten. Der Schalter in den Einstellungen speichert die Wahl. **Später** unterdrückt die automatische Meldung für dieselbe Version. Das Angebot bleibt im Update Manager sichtbar. Für Online-Abrufe gilt die bestehende Network-Shield-Freigabe.

Für ein lokales, offiziell signiertes Update die Datei als `NEBULOX/updates/NEBULOX-UPDATE.nbxu` auf die microSD kopieren und **Lokales Update prüfen** wählen. Für Online-Updates zeigt die Benachrichtigung Version, Datum, Paketgröße und signierte Hinweise. **Änderungen anzeigen** öffnet die vollständigen Release Notes. Nach dem Download muss die Installation separat bestätigt werden. Die Schaltfläche **Nein** ist beim Löschen des Downloads vorausgewählt. Lokal bereitgestellte Pakete werden durch den Update Manager behalten.

Der integrierte Weg aktualisiert kompatible Native-HOME-Versionen auf bestätigter emuMMC. Vor dem Austausch wird die laufende HOME-Datei gesichert. Nach der Prüfung der geschriebenen Datei wird ein Neustart angeboten. Die neue Version wird beim nächsten vollständigen Start sichtbar. Ordner für Spielstände, Musik, Themes und Einstellungen liegen außerhalb des Installationsziels.

## Rollback

Bei einem erkannten Fehler während des HOME-Austauschs versucht die Transaktion, die vorherige Datei aus dem Journal wiederherzustellen und zu prüfen. Bei einer offenen Transaktion sind weitere Installationen gesperrt. Stromverlust oder eine defekte SD können den automatischen Rückfall verhindern. In diesem Fall die Konsole ausschalten und `ulaunch/bin/uMenu/main` aus dem passenden Rollback-ZIP oder aus dem Unterordner `previous/` der verifizierten Transaktionssicherung auf die microSD zurückkopieren. Die Hinweise in `NEBULOX/install-backups/home-update-…/RECOVERY.txt` und der Pfad in `NEBULOX/install-backups/home-update.pending` bezeichnen die betreffende Sicherung. Die `.pending`-Datei nach erfolgreicher Wiederherstellung aus dem Installationsordner nehmen und zusammen mit der Sicherung aufbewahren. Anschließend normal über den vorgesehenen emuMMC-Eintrag starten.

## Paketierung für NebuloxLabs

Stabile Tags verwenden `vMAJOR.MINOR.PATCH` oder `MAJOR.MINOR.PATCH`. Ein HOME-Update bindet die Quellversion und die SHA-256-Werte der auf der Ziel-SD erwarteten `main.npdm` und `romfs.bin`. Updates für andere Ausgangsversionen oder mit neuen HOME-Begleitdateien brauchen ein passendes separates Kopierpaket. Versionsgleichstand, Downgrades, Test-Suffixe, ZIP-Dateien und Ziele wie `atmosphere/package3` sind von der integrierten Installation ausgeschlossen.

`sign_home_update.py` erzeugt `NEBULOX-UPDATE.nbxm` für die Angebotsprüfung und `NEBULOX-UPDATE.nbxu` für den Download und den lokalen Pfad. Der P-256-Schlüssel muss dem eingebauten öffentlichen Schlüssel entsprechen. Der private Signaturschlüssel gehört in die lokale Windows-Schlüsselablage. Als GitHub-Assets werden ausschließlich die beiden Ausgabedateien des Signierers benötigt. Versionsangabe, Datum, Release Notes, Nutzlastgröße und alle drei SHA-256-Werte sind signiert. Vor dem Installieren wird dieselbe authentifizierte Nutzlast erneut geprüft.

## Abnahme

| Szenario | Status |
| --- | --- |
| Separater Test-Installer 1.0.5 → 1.0.6-TEST am 04.12.2026 um 05:10–05:11, Neustart und Theme-Erhalt | Hardware-PASS |
| ARM64-Build des permanenten Managers und Paket-, Versions-, Signatur-, SHA-256-, Zielpfad- und Transaktionstests | Software-PASS |
| Permanenter lokaler Pfad, Installation, Rückfall, Neustart und Settings-Erhalt | Hardware-UNTESTED |
| Offizieller Online-Download, Bestätigungen, Fortschrittsanzeigen, spätere Meldungen, Touch und Controller in allen Themes | Hardware-UNTESTED. Offizielle Quelle derzeit privat und ohne Zugangsdaten nicht nutzbar. |

Der öffentliche Release heißt NEBULØX OS 1.0.5 – Genesis Edition. Der frühere 1.0.6-TEST-Build bleibt ein getrennter Hardware-Testbuild.
