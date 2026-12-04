# NEBULØX OS 1.0.5 · Genesis Edition · Lizenzstand zum permanenten Update Manager

Der Manager verwendet die vorhandenen statisch eingebundenen Komponenten libnx, Mbed TLS 2.28.10, cURL und json-c. Der Quellen-Audit enthält die vorhandenen Port-Rezepte, Quellarchive und Lizenztexte. Die neue Windows-Signierhilfe verwendet das separat zu installierende Python-Paket `cryptography`. Python-Module und private Schlüssel sind keine Bestandteile der Switch- oder Quellenarchive. Die dokumentierte Freigabe der eigenen Ressourcen bleibt abgeschlossen.

Der Newlib-Nachtrag enthält das gegen die lokale `.BUILDINFO` zugeordnete PKGBUILD für devkitA64-Newlib 4.6.0.20260123-4, den dazu geprüften Upstream-Tarball, den passenden devkitPro-Patch und die Lizenztexte. Siehe `SOURCES/LICENSING-FOLLOWUP/` im Quellen-Audit. Bei fünf statisch gelinkten Switch-Ports bleiben die tatsächlich benutzten funktionalen Änderungen und Buildschritte zu belegen. Byteidentische Build-Reproduktion ist ein eigener technischer Nachweis.

| Komponente | Verbleibender Nachweis | Möglicher Weg |
| --- | --- | --- |
| Native HOME und die fünf Switch-Ports | Korrespondierende Portänderungen und Buildskripte | Paketquellen und Buildrezepte der tatsächlichen SDK-Binaries beschaffen. Falls nicht verfügbar, HOME aus vollständig spezifizierten Portquellen getrennt neu bauen und abnehmen. |
| uLaunch uSystem/uLoader und Haze | Quellstände und Änderungen der tatsächlich gelinkten Bestandteile | Vollständigen Upstream-Quellenstand je Artefakt beschaffen oder einen nachweislich vollständigen Neubau getrennt erproben. |
| hbmenu/libconfig | Zum vorhandenen NRO korrespondierende LGPL-Bibliotheksquellen samt Änderungen und nutzbare Relink-Grundlage | Passenden Quellen- oder Objekt-/Linkstand beschaffen. Alternativ einen getrennten dokumentierten Relink-Build aus vollständigen Quellen abnehmen. |
| Hekate/Nyx | Quellen und Packeingänge für das gebündelte emuMMC-KIPM und Nyx-Ressourcen sowie Weitergabestatus des TSEC-Blobs | Nachweise der konkreten Artefakte bei den Upstreams beschaffen. Separaten Build mit nachvollziehbaren Quellen und Ressourcen überprüfen. |

Ein abgestimmtes Komplettpaket bleibt die bevorzugte Variante. Ein separater, nachweisbarer Neubau kann technische Gleichwertigkeit und Quellenumfang belegen, benötigt aber erneut Hardware-Abnahme und Zustimmung zum Austausch. Eine alternative Veröffentlichung mit getrennten offiziellen Upstream-Downloads würde die unaufgelösten Artefakte aus dem eigenen Download herausnehmen. Dann braucht der Nutzer zusätzliche Installationsschritte. Die Pflichten für weiter mitgelieferte oder statisch eingebundene Bestandteile bleiben bestehen.

Siehe [GNU GPLv2, Abschnitt 3](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html), [GNU LGPL 2.1, Abschnitt 6](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html) und [GNU-Lizenz-FAQ](https://www.gnu.org/licenses/gpl-faq.html).

Die offenen Drittanbieter-Freigabepunkte bleiben bestehen. Die vorhandenen Upstream-Binärdateien wurden für diesen Kandidaten beibehalten.
