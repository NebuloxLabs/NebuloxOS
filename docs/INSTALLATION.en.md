# NEBULØX OS 1.0.7.1 · Manual installation

This language update requires a working **NEBULØX OS 1.0.7 Genesis Edition** installation. A privately tested 1.0.7.1 build can be replaced in the same way. All five languages use the same package. Select your language in **Settings → Language**.

1. Download **MANUAL-UPDATE.zip** and `SHA256SUMS.txt`. Compare the ZIP's SHA-256 hash with the manifest. On Windows, use `Get-FileHash -Algorithm SHA256 <path-to-zip>`.
2. Power the Switch off completely. Keep your existing SD installation and emuMMC. Resolve any pending HOME update transaction through its normal procedure first.
3. Back up `ulaunch/bin/uMenu/main` from the SD card to a different location. Extract the ZIP and copy **only** `ulaunch/bin/uMenu/main` to the matching location on the SD card. Compare the installed file's SHA-256 hash with `HOME.sha256`.
4. Boot into your existing emuMMC. In **Settings → System information**, verify that Native HOME reports **1.0.7.1 – Genesis Edition**. The installed resource version can remain unchanged.
5. To revert, power the console off completely and restore the HOME file you backed up.

Manual replacement creates no signed transaction and requires no HOME boot confirmation. NPDM, RomFS and Recovery uSystem continue to come from the existing 1.0.7 installation. Automatic online installation remains disabled. The GitHub version check continues to see 1.0.7 as “Latest.”
