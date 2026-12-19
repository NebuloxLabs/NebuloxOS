# FAQ and troubleshooting

- **How do I upgrade to 1.0.8?** Back up the microSD, verify the release ZIP with SHA-256, and apply the manual overlay following the [installation guide](docs/INSTALLATION.en.md). Keep your working emuMMC and personal settings.
- **Why does Hekate/Nyx report a package3 mismatch?** The running Atmosphère version and the boot files on the SD card are checked separately. Review the existing boot configuration and complete upstream component setup. Integrity checks remain active.
- **DNS checks passed but a download failed.** Check the system date and time zone and the Hekate clock. DNS results apply to the queries tested. TLS checks the clock independently.
- **Why does c-ares report “Not supported”?** Check the firmware. Asynchronous DNS verification needs 23.0.0 or later. Legacy DNS is available separately.
- **Can I install NEBULØX directly online?** Public NEBULØX online installation is disabled. The System Update Center shows version information and separate qualified paths for supported upstream components.

[Compatibility and historical findings](COMPATIBILITY.md) · [Deutsch](FAQ.de.md)
