# NEBULØX OS 1.0.7.1 · Corresponding source

This archive contains the source and build inputs for the HOME-only Global Language Fix. See [the 1.0.7 build instructions](BUILD-1.0.7.md) for the pinned SDK, libraries, upstream uLaunch ZIP and build prerequisites. The HOME build entry point remains `scripts/Build-Phase1.ps1`. Its optional `-SdkPath` selects the isolated SDK with the previously verified HOME link inputs. The build used devkitA64 GCC 16.1.0 and libnx 4.12.0. The installed 1.0.7 NPDM, RomFS and Recovery uSystem are reused. The historical build evidence in this archive describes the 1.0.7 baseline.

The hotfix changes UI localization. Native HOME displays version 1.0.7.1 while the signed update and recovery protocol version remains 1.0.7. No signing material is needed for the manual HOME build.

The hardware-confirmed HOME SHA-256 is `491f03bd606911850dff4f19fed50ff1694553a4800284bf48e27f241e09fdb8`. Installation guides are in `docs`. The source archive manifest at `SHA256SUMS.txt` covers the current source snapshot.
