# NEBULØX OS 1.0.8 · Manual installation

Download [NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip) and [SHA256SUMS.txt](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/SHA256SUMS.txt). Verify the ZIP's SHA-256 before extracting it. German and English use the same package. Change the language under **Settings → Language**.

## Requirements

A working emuMMC with Atmosphère, Hekate/Nyx, and uLaunch 1.2.6. The tested setup uses emuMMC firmware 23.0.0, Atmosphère 1.12.3, and Hekate 6.5.6 with Nyx 1.9.5. See [UPSTREAM-BEZUG.tsv](UPSTREAM-BEZUG.tsv) for official downloads and SHA-256 hashes. Before installing NEBULØX for the first time on such an emuMMC, set up the remaining uLaunch files from the official upstream release. When upgrading, complete any pending HOME update transaction first.

## Copy the files and boot

1. Fully shut down the Switch and back up your microSD, including existing HOME, recovery, and configuration files.
2. Extract the ZIP and copy its **contents** to the microSD root. Merge the listed folders with the existing ones and replace only files supplied by the overlay. See [OVERLAY-CONTENTS.sha256](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/OVERLAY-CONTENTS.sha256) for the individual files.
3. Boot your usual emuMMC profile. Check that the HOME version under **Settings → System information** is 1.0.8.

```text
microSD/
├── atmosphere/contents/0100000000001000/exefs.nsp
├── bootloader/
│   ├── nebulox-bootlogo.bmp
│   └── payloads/NEBULOX-AP03.bin
├── NEBULOX/                 (included music and theme assets)
└── ulaunch/bin/uMenu/
    ├── main
    ├── main.npdm
    └── romfs.bin
```

Keep your working emuMMC, boot profiles, DNS Shield rules, and settings. The separate configuration examples are optional. Keep existing configuration files when upgrading. The manual overlay does not create an update transaction. Public NEBULØX online installation remains disabled.

The GitHub version check reports available versions. Use the manual package for a public upgrade. Keep existing SD contents, users, save data and emuMMC.

[Other language](INSTALLATION.de.md) · [Release v1.0.8](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)
