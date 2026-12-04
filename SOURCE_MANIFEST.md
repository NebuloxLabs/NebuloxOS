# Quellenzuordnung · NEBULØX OS 1.0.5 · Genesis Edition

Der Native-HOME-Build mit permanentem Update Manager stammt aus dem Quellbaum unter `NEBULOX/`. Die genaue Git-Revision und Datei-Prüfsummen stehen im Runtime-Manifest. Das Quellen-Audit enthält Buildskripte, Dashboard-Patches, Ressourcen und die PC-Signierhilfe. RomFS und alle übrigen Laufzeitdateien entsprechen dem vorherigen 1.0.5-Kandidaten. Geändert sind die HOME-Binärdatei für die Versionsanzeige und der Name des Hekate-emuMMC-Profils.

| Bereich im Quellen-Audit | Inhalt |
| --- | --- |
| `NEBULOX/` | Native HOME, Build-NativeHome.ps1, Patches, Hosttests, Projektlizenz und optimierte Grafikressourcen |
| `BUILD-INPUTS/` | Quell- und Ressourceninput 0.1.12 für HOME mit entferntem historischem NRO-Icon sowie fünf freigegebene Character-PNGs |
| `SOURCES/UPSTREAM/` | Gepinnte Releases und Submodule aus dem geprüften 1.0.4-Audit |
| `SOURCES/PORTS/`, `SOURCES/REFERENZEN/` und `SOURCES/AUDIT/` | Vorhandene Portquellen und Rezepte, neu ergänzte Referenzen für libconfig, PhysFS und deko3d sowie die tatsächliche 1.0.5-Linkinventur. |
| `LICENSES/`, `RELEASE-EVIDENCE/` | Originale Lizenztexte und historische Herkunftsbelege |
| `INSTALL-PROFILES/` | Hekate-Profile der CLEAN-Installation und archiviertes Original-BMP |

Zum HOME-Build `NEBULOX-0.1.12-HOME-Quellstand.zip` aus `BUILD-INPUTS` neben `NEBULOX` unter `baseline/backup-0.1.12/` ablegen. SHA-256 `5708d548e2b12b7cab34d2571551cc679ad32a2b51abf990df8f82e7ae991d4f`. Gegenüber der früheren Eingabe fehlt allein `icon.jpg` für den historischen NRO-Build. Alle anderen Einträge sind einzeln bytegeprüft. Das offizielle uLaunch-1.2.6-Release-ZIP ist der zweite, per `-ULaunchRelease` angegebene Build-Eingang. SHA-256 `f17a3bbf2736611361cd957b2a94e8968d4035183dc7b0b57f6d5ee68fd5fb22`. Der bestehende HOME-Build wurde mit devkitA64 GCC 16.1.0, libnx 4.12.0 und den dokumentierten Switch-Ports gebaut. Die Charakterbilder lassen sich aus den Original-PNGs mit `theme/make_character_art.py` erneut aufbereiten.

Die drei Musikoriginale liegen im MICRO-SD-ZIP. Die SHA-256-Zuordnung jeder Laufzeitdatei steht im [Runtime-Manifest](Documentation/RUNTIME_MANIFEST.tsv). Der Quellen-Audit ist der vorhandene dokumentierte Quellenstand. Die [Release-Blocker](RELEASE_BLOCKERS.md) benennen die fehlenden korrespondierenden Unterlagen.

Die bisher getrennten Newlib-Unterlagen und ihr Prüfsummenmanifest liegen im Archiv unter `SOURCES/LICENSING-FOLLOWUP/`. Die Paketierungsanleitung und Updateprüfung stehen in [UPDATE_MANAGER.md](Documentation/UPDATE_MANAGER.md).
