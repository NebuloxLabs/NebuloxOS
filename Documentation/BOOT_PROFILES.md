# Hekate-Startprofile · NEBULØX OS 1.0.5 · Genesis Edition

| Eintrag unter Launch | Pfad |
| --- | --- |
| NEBULOX OS 1.0.5 Genesis Edition - emuMMC | Vorhandenes Atmosphère-`package3`, `emummcforce=1`, eigenes Planeten-BMP als statisches Hekate-Startbild |
| Nintendo OFW - sysMMC | Das in 1.0.1 verwendete Stock-Profil mit `stock=1` und `emummc_force_disable=1`. `package3` ist Hekates Eingabedatei für dieses Stock-Profil. Keine zusätzlichen KIPs, sysModule, CFW-Optionen oder Patches im Eintrag. |

Der vorangegangene CLEAN-Kandidat enthielt weder das BMP noch eine `logopath`-Zeile. Das neue emuMMC-Profil referenziert die archivierte 720 × 1280 große unkomprimierte 32-Bit-BMP-Kopie vom 18.11.2026. SHA-256 `612b78ef5dc832a2011142987ed83d4b8c93ebb2b02c722cb9b329a39ae6a402`. Die vorhandene Hekate-Wartezeit wird genutzt. Hekate 6.5.5 überspringt den statischen Splash bei `bootwait=0` oder beim Start mit aktivierter Launch-Log-Anzeige. Die bestehende Hekate-Konfiguration regelt diese Anzeige. [Hekate 6.5.5 Startcode](https://github.com/CTCaer/hekate/blob/v6.5.5/bootloader/main.c)

Native HOME behält das geschützte `romfs/boot.jpg` mit Git-Blob `78ce38ad083c3485c37f71dbe21c1750e01eeaec` und das originale separate Logo. Die Bootanimation, A/B-Überspringen und 1850/900 ms bleiben bytegleich im bestehenden Build. Der Stock-Eintrag verweist auf kein NEBULØX-Bild. Im Profil stehen ausschließlich SD-Bootparameter. Es werden keine NAND-Daten oder persönliche emuMMC-Konfigurationen mitgeliefert.

## Upgrade

Bei der bisherigen Standardkonfiguration `bootloader/hekate_ipl.ini` sichern und danach **BOOT-PROFILES-UPGRADE** ins SD-Stammverzeichnis kopieren. Bei eigenen Hekate-Einträgen nur `bootloader/nebulox-bootlogo.bmp` kopieren. Im vorhandenen NEBULØX-emuMMC-Eintrag `logopath=bootloader/nebulox-bootlogo.bmp` ergänzen. Falls ein Stock-Eintrag fehlt, den folgenden Abschnitt ans Ende der bestehenden `hekate_ipl.ini` setzen.

```ini
[Nintendo OFW - sysMMC]
pkg3=atmosphere/package3
emummc_force_disable=1
stock=1
```

Zum Rückfall die eigene gesicherte INI zurückkopieren. Für den vorherigen unveränderten 1.0.5-Kandidaten gibt es ein separates Bootprofil-Rollback. Das hinzugefügte BMP kann danach entfernt werden, wenn kein eigenes Profil darauf verweist.

**Softwareprüfung:** INI-Abgleich gegen den früheren Stock-Eintrag, Format und Hash des Planeten-BMP sowie Vergleich sämtlicher übriger SD-Dateien. **Switch:** Hekate-Splash und Stock-Start dieses Pakets bleiben **UNTESTED**.
