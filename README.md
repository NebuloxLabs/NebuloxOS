[![NEBULØX OS 1.0.8 – Genesis Edition](docs/screenshots/genesis-banner-v1.0.8.svg)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)

# NEBULØX OS 1.0.8 – Genesis Edition

[Deutsch](README.de.md) · [![Release v1.0.8](https://img.shields.io/badge/Release-v1.0.8-2183bb)](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)

NEBULØX OS is a free, independent Nintendo Switch homebrew project. Genesis Edition combines a native HOME interface with 3D Coverflow, Glass Grid, six character themes, and a custom boot screen and soundtrack.

**[Official v1.0.8 release](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)** · [Installation guide](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/INSTALLATION.en.md) · [SHA-256 checksums](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/SHA256SUMS.txt)

[Manual overlay](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip)

**Installation:** Download the manual overlay and checksums from the release. **Public NEBULØX online installation stays disabled.**

## What's new in 1.0.8

- Three- and four-part version numbers have numeric ordering, stable tag handling and downgrade protection.
- System Update Center brings together NEBULØX, Atmosphère, Hekate/Nyx, overclocking and MissionControl. Qualified component updates check compatibility and file hashes, then back up affected files before replacement. The Atmosphère offline helper handles files outside the running system.
- Release checks for components wait for network readiness and retry transient failures.
- HOME restores the saved theme on return from a suspended game. Newly opened game details and the first downward step from the selected HOME cover lead to **Start**.
- The cold-start focus check reads Horizon when the cached background state may be stale. Hekate/Nyx preflight reports a package3 mismatch and keeps the integrity block in place.

## Features

### Native HOME

uLaunch-based HOME replacement with Premium Cyber Glass, 3D Coverflow and Glass Grid. Controller and touch input, handheld and TV profiles, animations and menu effects. Custom boot screen and soundtrack, quick menu, favourites, game collections and play statistics. The screenshot album displays existing captures.

### Character and theme engine

Six character designs with distinct artwork, plus Blue, Eclipse, Aurora, Crimson and Galaxy. Supports custom wallpapers, theme previews, translucent glass effects and adjustable animations.

### Recovery and updates

Signed local HOME packages use ECDSA P-256, SHA-256, version checks and compatibility checks. Installation backs up the previous HOME and records a transaction journal. Pre-HOME recovery can restore a verified backup when HOME is missing or damaged, replacement is interrupted, or boot is left unconfirmed. NebuloxBridge is the Windows helper for the tested local migration; NebuloxRecovery is the offline recovery tool. These tools were used in separate acceptance tests. The public release provides the manual overlay. The GitHub version check is read-only. Online installation is disabled.

### System Update Center

Check installed and available component versions, release notes and qualified update paths. Hekate/Nyx uses a separate path from Atmosphère. Installation is limited to verified configurations. A detected version alone does not establish that the matching boot files are on the SD card.

### Network Shield 2.0

emuMMC-specific hosts configuration for Atmosphère DNS-MITM. Legacy and asynchronous c-ares DNS checks, configuration validation, status, diagnostics, event log and export. On firmware 23.0.0, both methods blocked all 35 Nintendo domains tested. The result covers the tested DNS paths and targets. Other resolution paths, direct IP connections and future destinations are outside its scope. It provides no guarantee against account or console bans.

### Networking and system settings

Wi-Fi scanning, saved profiles, SSID grouping, signal strength, connection status and network information. Airplane mode through Nintendo Quick Settings. Numeric date and time entry, automatic clock setting, time zones, audio, controllers, system information, and firmware and Atmosphère detection. Sleep, restart and power off.

### Save management

Back up, restore, selectively delete and transfer saves locally between two Switch consoles. Pairing, encrypted TLS transport, SHA-256 integrity verification and progress reporting. Restore is subject to title, version and destination checks.

### File browser and gallery

Browse SD directories, inspect filenames and sizes, and open supported media. USB file access uses separately supplied Haze when available. General copying, deletion and installation in the built-in file browser are unavailable.

### Cheat System Utility

Import and use local cheat data offline, search online, match by title ID and build ID, and select, enable or disable cheats with persistent states. The installation workflow generates Atmosphère-compatible cheat files from the confirmed selection.

### Homebrew and mods

Find and launch homebrew from the SD card. Integrated download paths for supported components. Manage, verify and install local and online mods for supported titles. Availability depends on the module and context.

### Performance and accessories

Manage and update overclocking, configure performance profiles, view temperatures and available fan readings, and use fan controls. Manage and update MissionControl. Controller compatibility depends on the installed MissionControl version.

### Users and parental controls

Create local users and edit nicknames and avatars through native dialogs. PIN-based parental controls protect selected areas and features, including optional restrictions on save deletion. Safe user deletion remains future work.

### Additional system tools

System and storage overview, diagnostic report and rescue mode. Back up and restore NEBULØX settings, themes and favourites separately.

## Hardware verification

The 1.0.8 acceptance covered signed version transitions, boot confirmation and rollback on test setups, the qualified upstream stack, supported component updates and the HOME resume correction. The isolated private HTTPS test confirmed download, installation and persistent boot confirmation. Public NEBULØX online installation is still disabled. Release files and corresponding source were verified by SHA-256.

## Hardware gallery

Archived Nintendo Switch captures from the 1.0.7.1 Global Language Fix test build. They show the earlier interface, and personal information has been redacted.

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/en/01-display-and-appearance.png"><img src="docs/screenshots/en/01-display-and-appearance.png" alt="Display and appearance" width="420"></a><br><strong>Display and appearance</strong><br>Theme Centre, six character designs and visual settings.</td>
    <td width="50%"><a href="docs/screenshots/en/03-language.png"><img src="docs/screenshots/en/03-language.png" alt="Language selection" width="420"></a><br><strong>Language selection</strong><br>German, English, Spanish, Polish and Russian interface settings.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/en/02-network.png"><img src="docs/screenshots/en/02-network.png" alt="Network settings" width="420"></a><br><strong>Network settings</strong><br>Wi-Fi controls, airplane mode through Nintendo Quick Settings and the Network Shield entry.</td>
    <td width="50%"><a href="docs/screenshots/en/06-users.png"><img src="docs/screenshots/en/06-users.png" alt="User settings" width="420"></a><br><strong>User settings</strong><br>Create and edit local users, with names and profile pictures redacted.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/en/04-data-management.png"><img src="docs/screenshots/en/04-data-management.png" alt="Data management" width="420"></a><br><strong>Data management</strong><br>Save transfer, backup, restoration and transfer history.</td>
    <td width="50%"><a href="docs/screenshots/en/08-updates.png"><img src="docs/screenshots/en/08-updates.png" alt="Updates" width="420"></a><br><strong>Updates</strong><br>Version checks and local update controls. Online installation is disabled.</td>
  </tr>
  <tr>
    <td width="50%"><a href="docs/screenshots/en/14-controller-center.png"><img src="docs/screenshots/en/14-controller-center.png" alt="Controller Center" width="420"></a><br><strong>Controller Center</strong><br>MissionControl status, controller settings and current input.</td>
    <td width="50%"><a href="docs/screenshots/en/09-system-information.png"><img src="docs/screenshots/en/09-system-information.png" alt="System information" width="420"></a><br><strong>System information</strong><br>Native HOME, firmware and library versions on the test console.</td>
  </tr>
</table>

[Browse all 22 English hardware screenshots](docs/screenshots/en/README.md)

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

Use the [manual installation overlay](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-OVERLAY.zip) on an existing, working emuMMC. The [English installation guide](docs/INSTALLATION.en.md) explains first installation and upgrades. Firmware **23.0.0**, Atmosphère **1.12.3**, Hekate **6.5.6**, Nyx **1.9.5** and uLaunch **1.2.6** form the documented reference setup. See [Compatibility](COMPATIBILITY.md) and [Troubleshooting](FAQ.md) for scope and known issues.

[Corresponding 1.0.8 source](https://github.com/NebuloxLabs/NebuloxOS/releases/download/v1.0.8/NEBULOX-OS-1.0.8-GENESIS-SOURCE.zip) · [License notices](docs/LIZENZHINWEISE.md) · [Media and credits](docs/screenshots/MEDIA.md)

The older source snapshot in this repository is documented in [SOURCE-SNAPSHOT.md](SOURCE-SNAPSHOT.md). For the exact source of the released 1.0.8 build, use the corresponding source archive above.

## Release history and roadmap

[Changelog](CHANGELOG.md) · [Completed 1.0.8 roadmap](docs/ROADMAP-1.0.8.md) · [Future work](docs/ROADMAP.md)

## Project and credits

NEBULØX is an integrated HOME replacement with a custom interface and system tools. NebuloxLabs develops the interface, management features and recovery integration. uLaunch provides the HOME foundation. Atmosphère supplies services including DNS-MITM. Hekate and Nyx are separately sourced boot and maintenance components.

[uLaunch](https://github.com/XorTroll/uLaunch) · [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) · [Hekate / Nyx](https://github.com/CTCaer/hekate) · [libnx](https://github.com/switchbrew/libnx) · [SDL](https://github.com/libsdl-org/SDL)
