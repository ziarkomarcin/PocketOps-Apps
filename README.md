# PocketOps Apps

Firmware for the M5Stack Cardputer ADV. [Releases](../../releases) · [Builds](../../actions)

## System Info

Two screens show CPU speed, free heap, flash size, estimated battery level, uptime, microSD usage and build time. Press a key to switch screens. Insert the card before boot. No Wi-Fi credentials required.

Download **sysinfo-v0.1.2.bin** from Releases. Use your launcher's app installer (SD or WebUI). This image contains only the application. Never flash it at address 0. Keep a backup of your current app and data. If the launcher asks to repartition, cancel and check the layout first.

For launchers supporting the AMasetti APPS format, add `ziarkomarcin/PocketOps-Apps` as a public repository.

## Development

Use Python 3.12 and PlatformIO Core 6.1.18. Run `python scripts/build.py` from the repository root. Each apps/<id> directory needs app.json and a PlatformIO environment named adv. Bump the numeric x.y.z version before publishing changes.

Pushes to main build changed apps. Manual runs rebuild all. Actions artifacts include catalog.json, firmware and SHA-256 checksums. Successful builds publish new tags as <id>-vX.Y.Z with matching .bin assets. Existing releases are preserved. Checksums detect corruption and are not signatures.

## Hardware checks pending

Version 0.1.0 booted on a Cardputer ADV but clipped the right column in portrait mode. Version 0.1.1 keeps the board’s native landscape orientation. Both pages rendered correctly on hardware, but storage reported Unavailable.

Version 0.1.2 tests ESP-IDF SDSPI mounting at 10 MHz with a 1 MHz fallback. On Storage, press R to retry. SPI indicates a bus setup error, Mount indicates card or volume initialization failure, and FAT indicates a capacity query error. Automatic formatting is disabled. Hardware verification pending.

Test boot with and without microSD, keyboard navigation, measured battery estimate, return to Launcher and a second version install.
