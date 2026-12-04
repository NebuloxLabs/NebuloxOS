[English](./GUIDE.md) · [Deutsch](./GUIDE.de.md) · [Overview](README.md)

# Installation and updates

## Before you begin

A working compatible Switch setup, Hekate boot path and a configured emuMMC on microSD are required. Shut down the console and back up the card and emuMMC. Compare the package SHA-256 with the published manifest once the release is available.

## Clean installation

Extract the complete package to the root of a separate test card. In Hekate → Launch choose **NEBULOX OS 1.0.5 Genesis Edition - emuMMC**. **Nintendo OFW - sysMMC** is the separate Stock entry. Check Network Shield on emuMMC.

## Existing installation and rollback

With the console off, back up and replace the three HOME files together: `ulaunch/bin/uMenu/main`, `main.npdm` and `romfs.bin`. The separate boot-profile package is for the standard configuration. With custom profiles, rename the existing emuMMC section and preserve its settings. Restore your corresponding backups for rollback.

## Signed updates

Open Settings → Updates to check the official source or disable automatic checks. For an official local update, put `NEBULOX-UPDATE.nbxu` in `NEBULOX/updates/` and choose the local check. Online offers show signed notes and package size. The manager checks the source version, existing HOME companion files, signature and SHA-256, then requests explicit confirmation. Reboot after installation. Download cleanup is optional and defaults to No.

## Interrupted update

For unresolved errors, switch off and restore the verified previous HOME file from `NEBULOX/install-backups/` or the matching rollback ZIP. Follow the recovery instructions in that backup before clearing a pending transaction. The manager updates supported Native HOME payloads only.
