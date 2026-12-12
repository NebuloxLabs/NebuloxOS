# NEBULØX OS 1.0.6 · Genesis Edition · Install overlay B

Use the 11-file overlay and its corresponding HOME sources from the same release candidate. Verify the ZIP and its 11 entries against the SHA-256 manifests. Firmware 23.0.0 or later is required for both Network Shield DNS methods.

## CLEAN on a working test card

1. Back up the current card and emuMMC. Use a separate working test card and emuMMC for the clean installation.
2. Obtain Hekate 6.5.5 / Nyx 1.9.5, Atmosphère 1.12.2 with hbloader 2.4.5, hbmenu 3.6.1 and Haze, and uLaunch 1.2.6 directly from upstream. See [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv) for archives, hashes and paths. The Atmosphère bundle already supplies the required hbmenu.
3. Install the specified upstream files. Use the original Hekate payload for `payload.bin` and `atmosphere/reboot_payload.bin`. Leave `bootloader/update.bin` from the official Hekate ZIP in place.
4. Back up any existing boot profiles and emuMMC hosts configuration. Copy the 11 overlay files to the root of the card. Use `main`, `main.npdm` and `romfs.bin` from this overlay together.
5. Boot the test emuMMC and verify that HOME has SHA-256 `bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a`.

## UPGRADE and recovery

Work from a backup of the intended baseline. Check profiles, avatars, settings and saves before and after the upgrade. On a matching upstream setup, apply the overlay as in step 4. To recover, fully power off and restore the backed-up card state. The optional USB companion from the full bundle is outside this overlay.
