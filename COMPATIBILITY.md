# Compatibility

| Area | 1.0.8 reference setup |
| --- | --- |
| System | emuMMC with Switch firmware **23.0.0** |
| Runtime | Atmosphère **1.12.3** |
| Boot | Hekate **6.5.6** and Nyx **1.9.5** |
| HOME foundation | uLaunch **1.2.6** with the supplied HOME and recovery overlay |

See the [installation guide](docs/INSTALLATION.en.md) and [upstream references](docs/UPSTREAM-BEZUG.tsv). Newer firmware and other combinations require separate verification.

**Component updates:** A compatible version pair does not establish file integrity. Hekate/Nyx installation stays blocked if `package3` is unverified or differs from the running Atmosphère version. Atmosphère has a separate offline step for affected boot files.

**NEBULØX updates:** Use the manual overlay for public installation. Read-only GitHub version checks remain available. Public online installation is disabled. The private HTTPS test does not establish an online upgrade path for unchanged public clients.

## Historical hardware findings

### Important firmware compatibility notice

Full NEBULØX Network Shield 2.0 functionality requires Nintendo Switch system firmware 23.0.0 or later. Older firmware lacks asynchronous c-ares DNS verification. In a hardware test on firmware 19.0.0, HOME booted, Legacy DNS blocked 35/35, and c-ares correctly reported “Not supported.” On firmware 23.0.0, both DNS verification methods each blocked 35/35 of the tested Nintendo domains on real hardware. We recommend firmware 23.0.0 or later. Future firmware versions are subject to separate compatibility verification.

### Important: Date, Time & Network Protection

Check the date and time in both Hekate and Nintendo Switch System Settings. Set the correct time zone in System Settings as well. Incorrect settings can affect HTTPS connections and certificate validation, MissionControl and overclocking downloads, DNS protection checks, Network Shield status messages, and update checks.

On real hardware, the reported network features worked again after updating the console from firmware 21.2.0 to 23.0.0 and correcting a system date set to 2019. The exact internal cause of the Network Shield status message remains unconfirmed. For network or download issues, check the firmware version, date, time, and time zone first.

### Hardware observation, 12 December 2026 · Atmosphère 1.12.3

**HARDWARE-PASS for startup.** NEBULØX OS 1.0.6 Genesis Edition started on the existing test microSD with Atmosphère 1.12.3 and Nintendo Switch system firmware 23.0.0. Other functions remain unverified for this combination. This adds a verified startup configuration. The documented installation baseline remains Atmosphère 1.12.2.
