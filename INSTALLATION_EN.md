# Installing NEBULØX OS 1.0.5 · Genesis Edition

## Clean test installation

1. Power off the console and back up the card and emuMMC. Use a CFW-capable Switch with a working Hekate boot method and a configured, enabled emuMMC on a separate test card.
2. Check the SHA-256 of `NEBULOX-OS-1.0.5-MICRO-SD.zip` against `SHA256SUMS.txt`. Extract the ZIP contents, or copy the contents of `Nebulox Micro SD`, directly to the card root.
3. Open Hekate using the configured boot method. For manual payload injection, `payload.bin` is the included Hekate payload. Choose **NEBULOX OS 1.0.5 Genesis Edition - emuMMC** under **Launch**. The profile requires an enabled emuMMC.
4. Run the integrated Network Shield DNS test under **Settings → Network → Network Shield** in the controlled test environment. The emuMMC rules are in `atmosphere/hosts/emummc.txt`. The results cover the measured DNS queries.
5. Select any of the three WAV tracks under **Settings → Audio**. The original soundtrack is selected by default for a fresh configuration. Find the character designs under **Design & Display → Theme Center**.

## Upgrade and rollback

The SD upgrade supports functioning NEBULØX 1.0.4 and 1.0.5 installations with the compatible uLaunch 1.2.6 runtime. Back up `ulaunch/bin/uMenu/main`, `main.npdm` and `romfs.bin`. With the console off, copy the **SD-UPGRADE** contents to the SD root and replace all three files together.

To add the new music, copy the desired WAV files from `NEBULOX/music` in the complete package. Back up any personal tracks with matching names first. The upgrade ZIP contains HOME only. Existing boot profiles, emuMMC, DNS, PINs, saves and preferences remain in place.

Use the separate **BOOT-PROFILES-UPGRADE** for the splash image and Stock entry. For the unmodified 1.0.5 default profile, back up `bootloader/hekate_ipl.ini` and extract the ZIP to the SD root. For custom boot setups, copy the BMP, add its `logopath` to your own NEBULØX emuMMC entry and add the Stock section once. Both entries appear under **Launch**. [Boot profiles and rollback](Documentation/BOOT_PROFILES.md)

Restore the three backed-up files together to roll back. Select a classic theme before downgrading to 1.0.4 if desired. A clean install can be reversed using the card image saved before testing.

[Hardware checklist](Documentation/HARDWARE_ACCEPTANCE.md)

The [Update Manager](Documentation/UPDATE_MANAGER.md) handles compatible signed HOME updates. The SD rollback ZIP restores the previous HOME executable after an interrupted or failed update.
