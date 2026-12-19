# NEBULØX OS 1.0.8 · Genesis Edition

- Version management supports three- and four-part version numbers and compares them numerically. Signed HOME updates retain version gating, boot confirmation, and automatic rollback.
- The System Update Center brings together NEBULØX OS, Atmosphère, Hekate/Nyx, Overclocking, and MissionControl. Each component update path backs up affected files before replacement. The included offline helper can update Atmosphère outside the running system.
- Online component checks wait for the network to become ready and retry transient failures.
- When a cold boot reports a stale background state, HOME checks Horizon's current focus before drawing the first frame.

## Installation and update

Use the Genesis overlay and SHA256SUMS.txt for manual installation. Requirements and paths are in INSTALLATION.en.md. Public NEBULØX online installation remains disabled. Corresponding source, license notices, and upstream references are available separately.

## Stability fixes

- HOME loads the saved theme before its first frame when returning from a suspended game. A failed restore preserves the saved selection.
- Newly opened game details focus Start. Pressing Down from a game cover on HOME also reaches Start first.
- Hekate/Nyx preflight logs mismatches between the running Atmosphère version and package3. Mismatched boot files remain blocked.

[GitHub release v1.0.8](https://github.com/NebuloxLabs/NebuloxOS/releases/tag/v1.0.8)
