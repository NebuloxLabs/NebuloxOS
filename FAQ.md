# FAQ and troubleshooting

## Why does c-ares report “Not supported”?

Check the system firmware. Asynchronous verification requires firmware 23.0.0 or later. Legacy verification is separate.

## DNS verification passed, but a download failed. What should I check?

Check the date and time in Hekate and Switch System Settings, and check the console’s time zone. A passing DNS test confirms the result of the DNS queries it tested. An incorrect clock can still affect secure downloads.

### Important firmware compatibility notice

Full NEBULØX Network Shield 2.0 functionality requires Nintendo Switch system firmware 23.0.0 or later. Older firmware lacks asynchronous c-ares DNS verification. In a hardware test on firmware 19.0.0, HOME booted, Legacy DNS blocked 35/35, and c-ares correctly reported “Not supported.” On firmware 23.0.0, both DNS verification methods each blocked 35/35 of the tested Nintendo domains on real hardware. We recommend firmware 23.0.0 or later. Future firmware versions are subject to separate compatibility verification.

### Important: Date, Time & Network Protection

Check the date and time in both Hekate and Nintendo Switch System Settings. Set the correct time zone in System Settings as well. Incorrect settings can affect HTTPS connections and certificate validation, MissionControl and overclocking downloads, DNS protection checks, Network Shield status messages, and update checks.

On real hardware, the reported network features worked again after updating the console from firmware 21.2.0 to 23.0.0 and correcting a system date set to 2019. The exact internal cause of the Network Shield status message remains unconfirmed. For network or download issues, check the firmware version, date, time, and time zone first.
