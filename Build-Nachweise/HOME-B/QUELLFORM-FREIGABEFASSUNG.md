# Freigabefassung des HOME-B-Quellarchivs / HOME B release-source archive

Die wirksamen HOME-, Mesa- und SDL2-Quellbäume, Patchserien und Buildskripte sind unverändert. Eine generierte Meson-Befehlsliste mit lokalen Pfaden wurde aus der Freigabefassung ausgelassen. Die Meson-Cross-Konfiguration bleibt enthalten.

Die beiliegenden cURL- und Mbed TLS-Quellbäume sind in den als release-source gekennzeichneten Archiven enthalten. Ausgelassen sind ausschließlich Testdaten und Teile mit eingebetteten Testschlüsseln, darunter ein cURL-Dokumentationsbeispiel und Mbed TLS library/certs.c. Der vorhandene Linknachweis weist keinen Bezug zu den dortigen Testzertifikaten oder Testschlüsseln aus. Alle enthaltenen Dateien dieser beiden Upstream-Quellbäume waren im Bytevergleich unverändert. Für die vollständigen Upstream-Testdaten und die exakt gepinnten Rezepte sind Originalbezug und beide Prüfsummen in UPSTREAM-QUELLARCHIVE.tsv angegeben.

The effective HOME, Mesa and SDL2 source trees, patches and build scripts are unchanged. A generated Meson command list with local paths was omitted. The Meson cross configuration remains available. The release-source archives for cURL and Mbed TLS omit selected test fixtures with test credentials. UPSTREAM-QUELLARCHIVE.tsv records the exact upstream downloads and their checksums.
