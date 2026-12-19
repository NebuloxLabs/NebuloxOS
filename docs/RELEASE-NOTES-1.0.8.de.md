# NEBULØX OS 1.0.8 · Genesis Edition

- Die Versionsverwaltung unterstützt drei- und vierteilige Versionsnummern und vergleicht sie numerisch. Signierte HOME-Updates behalten Versionssperre, Startbestätigung und automatische Rücksicherung.
- Das System Update Center bündelt NEBULØX OS, Atmosphère, Hekate/Nyx, Overclocking und MissionControl. Die getrennten Komponentenpfade sichern betroffene Dateien vor dem Austausch. Atmosphère lässt sich mit dem mitgelieferten Offline-Helfer außerhalb des laufenden Systems aktualisieren.
- Die Onlineprüfung für Komponenten wartet auf Netzwerkbereitschaft und wiederholt vorübergehend fehlgeschlagene Abfragen.
- Beim Kaltstart mit einem veralteten Hintergrundstatus prüft HOME den tatsächlichen Horizon-Fokus, bevor es den ersten Frame zeichnet.

## Installation und Aktualisierung

Für die manuelle Installation das Genesis-Overlay und SHA256SUMS.txt verwenden. Voraussetzungen und Pfade stehen in INSTALLATION.de.md. Die öffentliche NEBULØX-Online-Installation bleibt gesperrt. Quellarchiv, Lizenzhinweise und Upstream-Nachweise sind separat verfügbar.

## Stabilitätskorrekturen

- HOME lädt das gespeicherte Theme bei der Rückkehr aus einem suspendierten Spiel vor dem ersten Frame. Eine fehlgeschlagene Wiederherstellung behält die gespeicherte Wahl.
- Nach Öffnen neuer Spieldetails wird Starten fokussiert. Auch der Abwärtsschritt vom Cover auf HOME erreicht zuerst Starten.
- Die Hekate-/Nyx-Vorprüfung protokolliert Abweichungen zwischen laufender Atmosphère-Version und package3-Datei. Abweichende Boot-Dateien bleiben gesperrt.

[Release v1.0.8 auf GitHub](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)
