# NEBULØX OS 1.0.5 · Ladeanzeige und Theme-Center-Fokus

## Hardwarebefund vom 03.12.2026

Im Theme-Center-Build `3e20459` blieb der Blitz auch ohne aktiven Ladevorgang sichtbar. Das Foto zeigt den Blitz mit schwarzer Kachel neben der Batterie. Der Nutzer meldete außerdem, dass der Fokus von oben nicht direkt nach unten zu den Designs wechselte.

## Ladeanzeige

Der früher verwendete PSM-Status war auf der Testkonsole als alleiniger Nachweis für eine aktive Akkuladung ungeeignet. Das vorhandene PSM-Sampling für Prozentwert und Ladegerät bleibt erhalten. Der Blitz verwendet jetzt die Systemstatus-Abfrage des Ladecontrollers über Horizons I²C-Dienst. Der Worker liest ausschließlich das Statusregister `REG08` des BQ24193. Bei bestätigter Vorladung oder Schnellladung mit gültiger Eingangsspannung erscheint der Blitz. Bei inaktiver oder beendeter Ladung, fehlender Versorgung, USB-OTG und fehlerhafter Abfrage bleibt er aus. Eine gerundete Prozentanzeige von 100 % erzwingt keine Anzeigeentscheidung. [TI-Datenblatt, REG08](https://www.ti.com/lit/ds/symlink/bq24193.pdf#page=32) · [libnx-I²C-Schnittstelle](https://raw.githubusercontent.com/switchbrew/libnx/master/nx/include/switch/services/i2c.h)

Bei sichtbarem HOME liest der Worker ungefähr alle 250 ms. Fehler werden mit Abstand erneut geprüft. Bei Fokusverlust und nach dem Aufwachen wird der gespeicherte Anzeigestatus verworfen. Der Blitz sitzt ohne separates Hintergrundrechteck in der Batterie und nutzt Farbe und Form des aktiven Themes. Außerhalb des Theme-Centers wurde die Navigation nicht geändert.

## Theme Center · Fokuswege

- Rechts von der aktiven Rubrik **Design & Darstellung** führt zur ersten Designkachel.
- Unten auf **NEBULØX Original Design** beziehungsweise **Character Edition** führt zur mittleren Designkachel.
- Unten auf **Bildschirmgröße anpassen** führt zur fünften Designkachel.
- Von der Kachelreihe führt Oben zur entsprechenden Schaltfläche und Unten zu den Designoptionen. Steuerkreuz und Analogstick nutzen dieselbe Fokuslogik. Ein Wechsel der Fokusposition aktiviert kein Design.

## Switch-Abnahme · UNTESTED

1. Im Akkubetrieb und beim Abdocken oder Abziehen des USB-C-Kabels prüfen, dass der Blitz ausblendet. Wenn ein anderes Kabel weiter lädt, gilt dessen tatsächlicher Ladestatus.
2. Unter 100 % im Dock und per USB-C prüfen, dass der Blitz bei aktiver Ladung innerhalb des Batteriesymbols erscheint. Vollständig laden und prüfen, dass er nach Ende der Ladung ausblendet. Beim Aufwachen aus Standby nochmals vergleichen.
3. NØXI Pixel und mindestens ein weich gerundetes Character-Theme prüfen. Der Blitz hat keine dunkle Kachel hinter sich. Akku-Prozentwert und Batterierahmen müssen lesbar bleiben.
4. Beide Designkategorien mit Steuerkreuz und Analogstick prüfen. Vom Kategorienwechsel und von der TV-Bildgrößen-Schaltfläche muss Unten direkt zur Kachelreihe führen. Touch-Auswahl und Abbruch der Vorschau erneut prüfen.

Das Upgrade gehört auf eine Test-SD. Die Dateien in `ulaunch/bin/uMenu/` zusammen kopieren. Das Rollback stellt den Theme-Center-Stand `3e20459` wieder her.

## Optische Nachkorrektur · 03.12.2026

Der Nutzer bestätigte die sichtbare Ladeanzeige im Vorgänger `feb73b3`. Auf seinem Foto sitzt der Blitz rechts im Batterierahmen. Im Folge-Build wird er am Mittelpunkt des Rahmens ausgerichtet. Die volle Akkuanzeigebreite steht auch während der Ladung zur Verfügung. Die Kontur in der dunklen Theme-Farbe bleibt auf die Blitzform begrenzt.

Switch-Nachtest für den Folge-Build: Den Blitz in der Mitte des Rahmens bei wenigen und vielen Prozent prüfen. Sichtbarkeit bei Ladeende, Abdocken und USB-C-Abziehen weiterhin getrennt testen. Das Rollback dieses Folge-Builds stellt `feb73b3` wieder her.
