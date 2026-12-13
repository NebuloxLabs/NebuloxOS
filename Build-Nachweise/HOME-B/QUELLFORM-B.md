# Korrespondierende HOME-Quellen · Genesis 1.0.6 B

Das Paket begleitet das 11-Dateien-Overlay mit Native HOME B. SHA-256 der ausführbaren Datei bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a. Die Linkarchiv-Tabelle und das Manifest binden den Quellsatz an den tatsächlich ausgeführten Build.

| Eingabe | Effektive Quellen und Bauform |
| --- | --- |
| Native HOME | src/h/RC4/Gepatchter-Quellbaum sowie Native- und Lokalisierungsdateien in src/h/RC4/Build-Eingaben/NEBULOX. Build-SDL2-B-From-Frozen.ps1 ist das unverändert von A übernommene Buildskript. Upstream-NPDM enthält die Metadatenquellen. |
| Mesa EGL und GLAPI | src/mesa-20.1.0-rc3, Upstream-Archiv, Switch-Patch, beide Python-XML-Patches und der beim Build bestätigte Newlib-Kompatibilitätspatch. Build-Nachweise/Mesa enthält Generatorausgaben und ausgewählte Konfiguration. |
| SDL2 | src/SDL2-2.28.5, gepinntes Eingangsarchiv und tatsächlich angewandter Patch des Switch-Rezepts 2.28.5-4. Der wirksame Baum enthält configure, config.status, config.log, Makefile und GNU Libtool. Der daraus erzeugte SDL_config.h ist bytegleich mit dem Original. |
| Übrige Linkarchive | Vorhandene unveränderte Quellpakete, Portrezepte und werkzeugbezogene Quellen unter Quellreferenzen. Die unveränderten Linkarchive entsprechen dem RC4-Stand per SHA-256. |
| Lizenzhinweise | Lizenzen und die ursprünglichen Datei-Notices im wirksamen Quellbaum. Beigefügt sind insbesondere GPLv2, SDL2 einschließlich des Switch-Tastatur-Nachweises und des BSD-Hinweises für den YUV-Konverter, Mesa-Dateilizenzen sowie die Notices der übrigen Portbibliotheken. |

## Build und Installation

1. devkitPro-Switch-SDK mit devkitA64 GCC 16.1.0 und libnx 4.12.0-1 als beschreibbare isolierte Kopie bereitstellen. Exakte Versionen, Archivnamen und SHA-256 der Hostwerkzeuge stehen in Build-Nachweise/HOST-BUILDTOOLS.tsv. Python 3.13 und die aufgeführten Hostpakete separat bereitstellen.
2. Für Mesa inputs und scripts/build_mesa_a.py in einen frischen Arbeitsstamm mit separaten sdk-, src-, evidence- und temp-Ordnern übernehmen. Die gepinnten Hostpakete unter ihren Originalnamen nach inputs legen. Die dokumentierte Schrittfolge ist prepare, compat, configure, build, metadata. Sie installiert in ein getrenntes Mesa-Staging. Übernommen werden nur EGL und GLAPI sowie gegebenenfalls die zugehörigen Header/Metadaten. Für den geprüften Build waren Header und Metadaten bytegleich.
3. Für SDL2 scripts/build-sdl2-b.ps1 mit scripts/build-sdl2-b.sh aus einem frischen Arbeitsstamm mit der separaten Mesa-SDK-Kopie und den gepinnten inputs verwenden. Das Skript richtet für Autotools vorübergehend W: ein. Der Build installiert isoliert mit DESTDIR. Für HOME wird ausschließlich libSDL2.a in die SDK-Kopie übernommen. Die übrigen SDL2-Installationsausgaben bleiben im Staging.
4. Das offizielle uLaunch.zip des Tags 1.2.6 separat beziehen. Erwarteter SHA-256 f17a3bbf2736611361cd957b2a94e8968d4035183dc7b0b57f6d5ee68fd5fb22. Build-SDL2-B-From-Frozen.ps1 mit diesem Archiv als -ULaunchRelease, der vorgesehenen SDK-Kopie als -DevkitPro und einem eindeutigen -RunName ausführen. [Offizieller uLaunch-Release](https://github.com/XorTroll/uLaunch/releases/tag/1.2.6)
5. Die Overlay-Installationsanleitung liegt auf Deutsch und Englisch bei. Der Quellsatz und das Binär-Overlay werden bei einer später genehmigten Veröffentlichung am selben Bezugsort bereitgestellt. [GPLv2 § 3](https://spdx.org/licenses/GPL-2.0-only.html)

Die mitgelieferte Meson-Cross-Datei dokumentiert die tatsächlich verwendeten Einstellungen. Lokale absolute Pfade wurden in dieser Lesekopie durch Platzhalter ersetzt. Die Buildskripte erzeugen die konkreten Pfade der eigenen Arbeitskopie.
