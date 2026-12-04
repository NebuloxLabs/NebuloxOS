[English](./COMPATIBILITY.md) · [Deutsch](./COMPATIBILITY.de.md) · [Overview](README.md)

# Compatibility, limits and hardware validation

## Baseline and requirements

The package targets CFW-capable Switch systems with emuMMC. It includes Atmosphère 1.12.2, Hekate 6.5.5 / Nyx 1.9.5 and uses the uLaunch 1.2.6 runtime. Previous hardware runs included modchip and payload-start consoles, including HOS 23.0.0 and 23.5.0. Those results do not establish support for all models or firmware versions.

## Recorded hardware results

Earlier builds confirmed Native HOME boot on two consoles, GameCard launch, 35/35 DNS blocks in both tested resolver paths, local save transfer with verified inbox storage, touch Coverflow and live cheat activation on the documented titles. The separate installer upgraded 1.0.5 to 1.0.6-TEST and retained the theme on 4 December 2026.

## Exact Genesis candidate

PC verification covers the ARM64 build, protected assets and the matching copy-based upgrade and rollback. Clean installation, Hekate splash and stock boot on this exact build, permanent local updates and official online installation on Switch remain **Hardware-UNTESTED**.

## Known limitations

- Network Shield filters DNS; Nintendo’s connection test can fail while allowed HTTPS still works. It does not confirm system-wide isolation or guarantee ban protection.
- Sensors, sys-clk, MissionControl and live cheats depend on supported hardware or services. Nintendo’s WLAN applet remains a fallback.
- TV underscan application depends on system and display behavior. Immediate scaling across all software is unverified.
- Parental controls cover selected NEBULØX actions. The updater does not install Atmosphère, firmware, games or arbitrary ZIPs.
