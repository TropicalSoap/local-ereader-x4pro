# Local eReader Firmware (Xteink X4 Pro)

Open-source firmware for the **Xteink X4 Pro** e-reader (ESP32-S3, 4.3" e-ink with touch, dual frontlight, 8 MB PSRAM).
It is a fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) by Dave Allie and
contributors, released under the MIT License. The EPUB reading engine comes from upstream; this fork adds a
touch-first UI, reading goals and local phone sync on top.

Companion Android app: [local-ereader-android](https://github.com/TropicalSoap/local-ereader-android).

This is not official CrossPoint and is not affiliated with Xteink. If you want the upstream project, go to
[crosspoint-reader/crosspoint-reader](https://github.com/crosspoint-reader/crosspoint-reader).

## What this firmware adds

- **Aurelius-Dark theme**: a high-contrast, monospace HUD look (`AURELIUS // LABEL` headers, tick rulers, segmented
  progress bars). The EPUB body text is not restyled.
- **Touch-first UI**: tappable headers, back/exit buttons, library tabs and reader toolbar, with the physical buttons
  still working everywhere.
- **Reading goals and daily chunks**: set a finish date for a book and get a daily chunk to read
  (`1000 chars = 1 page`), with streaks and a reading calendar.
- **Library shelves**: `ALL / READING / UNREAD / FINISHED`, with a "Continue reading" home screen.
- **Highlights, bookmarks and notes**: page and drag highlights, chapter search, and a plain-file vault on the SD card
  (`/.crosspoint/`) that you can back up or read on any computer.
- **Local-only phone-to-reader sync over Bluetooth Low Energy (BLE)**: reading spot, goals, chunks, highlights and
  bookmarks move directly between your phone and the reader. No cloud server, no account. The design is in
  [docs/SYNC_PLAN.md](docs/SYNC_PLAN.md).
- **Reliability work for this hardware**: sleep/wake diary and crash reports on the SD card
  (`/.crosspoint/sleep_trace.txt`, `crash_report.txt`), a bootloop guard, and app-only flashing that does not touch
  the bootloader.
- Official GitHub OTA is disabled so an upstream update cannot overwrite this fork.

See [CHANGELOG.md](CHANGELOG.md) for what changed versus upstream and [USER_GUIDE.md](USER_GUIDE.md) for how to use
the reader.

## Build and flash

Requirements: [pioarduino PlatformIO Core](https://github.com/pioarduino/platformio-core), Python 3.8+, and a USB-C
data cable. Clone with submodules (the display/board SDK is [freeink-sdk](https://github.com/Free-Ink/freeink-sdk)):

```sh
git clone --recursive https://github.com/TropicalSoap/local-ereader-x4pro
cd local-ereader-x4pro
git submodule update --init --recursive   # if you cloned without --recursive
```

Build, then flash the app over USB (the reader shows up as `Espressif USB JTAG/serial debug unit`, `303a:1001`):

```sh
pio run -e x4pro
pio run -e x4pro -t upload      # app-only: the bootloader is not rewritten
./scripts/flash-app-only.sh     # alternative app-only flasher
```

`x4pro` is the default PlatformIO environment, so a plain `pio run` does the same. Use
`pio run -e x4pro_debug -t upload` for verbose serial logging.

Do **not** use the official CrossPoint web flasher for these builds; it installs stock CrossPoint and overwrites this
firmware. Before flashing, keep a backup of your current app image (see
[firmware-backups/README.md](firmware-backups/README.md)). If the UI gets stuck, hold **Down** while powering on to
open the SD-card firmware picker.

### Tests

```sh
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test --output-on-failure -j
```

More developer docs: [docs/contributing/getting-started.md](docs/contributing/getting-started.md),
[CONTRIBUTING.md](CONTRIBUTING.md), [MASTER_PLAN.md](MASTER_PLAN.md).

## Credits and license

MIT License. CrossPoint Reader is Copyright (c) 2025 Dave Allie; changes in this fork are Copyright (c) 2026
TropicalSoap. See [LICENSE](LICENSE). CrossPoint was inspired by
[diy-esp32-epub-reader](https://github.com/atomic14/diy-esp32-epub-reader).

[![Fund upstream CrossPoint](https://img.shields.io/badge/%F0%9F%91%91_Fund_upstream-royalty.dev-BB953A?style=for-the-badge&labelColor=1a1a1a)](https://app.royalty.dev/crosspoint-reader/crosspoint-reader)

The funding badge supports **official CrossPoint**, not this fork.
