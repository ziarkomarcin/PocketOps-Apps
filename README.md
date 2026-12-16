# PocketOps Apps

Firmware for the M5Stack Cardputer ADV. [Releases](../../releases) · [Builds](../../actions)

## PocketOps controls

Use **Fn + Esc** to exit apps. Esc alone is reserved for local navigation or cancellation. Use apps/common/controls.h to check the physical keys together, including during long-running operations. Wait for both to be released before rebooting.

## SysInfo

- **System** shows CPU, physical flash capacity, unallocated flash, estimated battery and uptime. Free Flash counts gaps between partitions and the unused tail. The prefix before the first partition is excluded. No partition changes are made.
- **Memory** shows the internal heap, free heap RAM, largest allocatable RAM block, running app partition size and largest unallocated flash gap. A gap does not guarantee app installation because alignment and Launcher policy also matter.
- **Storage** shows the mounted microSD volume, used and free space from FAT allocation counts. The bar shows usage. Small nonzero amounts have a one-pixel minimum. Display units are binary and rounded.

Space cycles pages. Esc returns home. R remounts the card on Storage. Hold Fn, tap Esc and release both to request Launcher via a timed wake. Enable "DeepSleep starts Launcher" and "Boot to Launcher" in Launcher settings for automatic menu entry if available. Otherwise press Enter at the Launcher splash. If wake bypasses Launcher, use the hardware reset to reach it. No boot settings or partitions are modified. Insert the card before boot. No Wi-Fi credentials required.

Download **sysinfo-v0.2.0.bin** from Releases. Use your launcher's app installer (SD or WebUI). This image contains only the application. Never flash it at address 0. Keep a backup of your current app and data. If the launcher asks to repartition, cancel and check the layout first.

For launchers supporting the AMasetti APPS format, add `ziarkomarcin/PocketOps-Apps` as a public repository.

## Development

Use Python 3.12 and PlatformIO Core 6.1.18. Run `python scripts/build.py` from the repository root. Each apps/<id> directory needs app.json and a PlatformIO environment named adv. Bump the numeric x.y.z version before publishing changes.

Pushes to main build changed apps. Manual runs rebuild all. Actions artifacts include catalog.json, firmware and SHA-256 checksums. Successful builds publish new tags as <id>-vX.Y.Z with matching .bin assets. Existing releases are preserved. Checksums detect corruption and are not signatures.

## Hardware checks pending for 0.2.0

Check three pages, SD refresh with and without a card, Fn + Esc exit and flash gaps against the Launcher partition map. The previous SD reference-file test was removed.
