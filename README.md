[![NEBULØX OS 1.0.7 – Genesis Edition](docs/screenshots/genesis-banner-v1.0.7.svg)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)

# NEBULØX OS 1.0.7 – Genesis Edition

[Deutsch](README.de.md)

NEBULØX OS is a free, independent Nintendo Switch homebrew project. Genesis Edition combines a native HOME interface with 3D Coverflow, Glass Grid, six character themes, and a custom boot screen and soundtrack.

**[Official v1.0.7 release](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7)** · [Installation guide](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/INSTALLATION.en.md) · [SHA-256 checksums](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/SHA256SUMS.txt)

## What’s new in 1.0.7

- **Recovery before HOME starts.** A transaction journal and SHA-256 checks allow recovery to restore a verified HOME backup. Switch hardware testing confirmed the signed local transition from Genesis 1.0.6 B, manual boot confirmation, and automatic rollback.
- **Clearer Wi-Fi scanning.** Compatible entries with the same SSID are grouped, with connection status and signal strength. The Network menu opens native Nintendo Quick Settings for airplane mode.
- **Date, time and navigation.** Numeric entry, time zone selection, and the native automatic clock setting. 1.0.7 also improves focus navigation, UTF-8 rendering, and the update interface.
- **Management from HOME.** Back up, restore, transfer and selectively delete saves. Create users, edit nicknames and avatars, and manage parental controls. Homebrew management, a file manager, cheats, MissionControl, overclocking and fan controls are also available.

## Hardware gallery

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/airplane-mode.jpg"><img src="docs/screenshots/airplane-mode.jpg" alt="Airplane mode in Network settings" width="420"></a><br><strong>Airplane mode in Network settings</strong><br>Captured during 1.0.7 hardware testing.</td>
    <td width="50%"><a href="docs/screenshots/system-information.jpg"><img src="docs/screenshots/system-information.jpg" alt="System information" width="420"></a><br><strong>System information</strong><br>Native HOME 1.0.7 on Switch firmware 23.0.0.</td>
  </tr>
</table>

### Historical hardware captures

Earlier development builds of the local update interface.

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/historical-signature-check.jpg"><img src="docs/screenshots/historical-signature-check.jpg" alt="Signature and SHA-256 checks" width="420"></a><br><strong>Signature and SHA-256 checks</strong><br>Archived capture of 1.0.5 before the local test update.</td>
    <td width="50%"><a href="docs/screenshots/historical-update-restart.jpg"><img src="docs/screenshots/historical-update-restart.jpg" alt="Boot after the local test update" width="420"></a><br><strong>Boot after the local test update</strong><br>Archived capture of 1.0.6-TEST.</td>
  </tr>
</table>

## Six character designs

Original Genesis Edition artwork. Select any image to open it at full size.

<table>
  <tr>
    <td width="33%"><a href="docs/screenshots/noxi-pixel.jpg"><img src="docs/screenshots/noxi-pixel.jpg" alt="NØXI Pixel" width="280"></a><br><strong>NØXI Pixel</strong><br>Crystals and floating islands in pixel art.</td>
    <td width="33%"><a href="docs/screenshots/noxi-3d.jpg"><img src="docs/screenshots/noxi-3d.jpg" alt="NØXI 3D" width="280"></a><br><strong>NØXI 3D</strong><br>A sunlit river valley with floating islands.</td>
    <td width="33%"><a href="docs/screenshots/lumi-fantasy.jpg"><img src="docs/screenshots/lumi-fantasy.jpg" alt="LUMI Fantasy" width="280"></a><br><strong>LUMI Fantasy</strong><br>A lush fantasy world with glowing crystals.</td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/screenshots/vyra-magic.jpg"><img src="docs/screenshots/vyra-magic.jpg" alt="VYRA Magic" width="280"></a><br><strong>VYRA Magic</strong><br>Violet moonlight and glowing butterflies.</td>
    <td width="33%"><a href="docs/screenshots/kobalt-cyber.jpg"><img src="docs/screenshots/kobalt-cyber.jpg" alt="KØBALT Cyber" width="280"></a><br><strong>KØBALT Cyber</strong><br>Blue high-tech gear beneath a starry sky.</td>
    <td width="33%"><a href="docs/screenshots/pyro-crimson-magic.jpg"><img src="docs/screenshots/pyro-crimson-magic.jpg" alt="PYRØ – Crimson Magic" width="280"></a><br><strong>PYRØ – Crimson Magic</strong><br>A crimson sky with floating companions and glowing crystals.</td>
  </tr>
</table>

## Installation and compatibility

The [manual installation overlay](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/NEBULOX-OS-1.0.7-GENESIS-OVERLAY.zip) is intended for a prepared emuMMC using Hekate and Atmosphère. The [English installation guide](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/INSTALLATION.en.md) covers prerequisites and separately sourced components. The [corresponding source archive](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/NEBULOX-OS-1.0.7-GENESIS-QUELLEN.zip) and [license notices](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.7/LIZENZHINWEISE.md) are included with the release.

Full Network Shield 2.0 functionality, including asynchronous c-ares DNS verification, requires Nintendo Switch firmware **23.0.0 or later**. Legacy DNS remains available on older firmware. On firmware 23.0.0, both methods blocked all 35 Nintendo domains tested on hardware. That result applies to the tested setup. If networking or downloads fail, check your firmware, date, time and time zone in Hekate and the system settings.

The GitHub version check is read-only. **Online installation remains disabled pending separate acceptance.** See the [release notes](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.7) for the occasional boot-logo hang.

[Media and credits](docs/screenshots/MEDIA.md)
