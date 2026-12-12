# NEBULØX OS 1.0.6 · Genesis Edition · Install overlay B

### Important firmware compatibility notice

Full NEBULØX Network Shield 2.0 functionality requires Nintendo Switch system firmware 23.0.0 or later. Older firmware lacks asynchronous c-ares DNS verification. In a hardware test on firmware 19.0.0, HOME booted, Legacy DNS blocked 35/35, and c-ares correctly reported “Not supported.” On firmware 23.0.0, both DNS verification methods each blocked 35/35 of the tested Nintendo domains on real hardware. We recommend firmware 23.0.0 or later. Future firmware versions are subject to separate compatibility verification.

### Important: Date, Time & Network Protection

Check the date and time in both Hekate and Nintendo Switch System Settings. Set the correct time zone in System Settings as well. Incorrect settings can affect HTTPS connections and certificate validation, MissionControl and overclocking downloads, DNS protection checks, Network Shield status messages, and update checks.

On real hardware, the reported network features worked again after updating the console from firmware 21.2.0 to 23.0.0 and correcting a system date set to 2019. The exact internal cause of the Network Shield status message remains unconfirmed. For network or download issues, check the firmware version, date, time, and time zone first.

Use the 11-file overlay and its corresponding HOME sources from the same release candidate. Verify the ZIP and its 11 entries against the SHA-256 manifests.

## CLEAN on a working test card

1. Back up the current card and emuMMC. Use a separate working test card and emuMMC for the clean installation.
2. Obtain Hekate 6.5.5 / Nyx 1.9.5, Atmosphère 1.12.2 with hbloader 2.4.5, hbmenu 3.6.1 and Haze, and uLaunch 1.2.6 directly from upstream. See [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv) for archives, hashes and paths. The Atmosphère bundle already supplies the required hbmenu.
3. Install the specified upstream files. Use the original Hekate payload for `payload.bin` and `atmosphere/reboot_payload.bin`. Leave `bootloader/update.bin` from the official Hekate ZIP in place.
4. Back up any existing boot profiles and emuMMC hosts configuration. Copy the 11 overlay files to the root of the card. Use `main`, `main.npdm` and `romfs.bin` from this overlay together.
5. Boot the test emuMMC and verify that HOME has SHA-256 `bfcbeb02092bd6f08581abc42740d05c3e5d6d62a2209bda04aea042721fa17a`.

## UPGRADE and recovery

Work from a backup of the intended baseline. Check profiles, avatars, settings and saves before and after the upgrade. On a matching upstream setup, apply the overlay as in step 4. To recover, fully power off and restore the backed-up card state. The optional USB companion from the full bundle is outside this overlay.
