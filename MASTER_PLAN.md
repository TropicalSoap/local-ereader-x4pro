# X4 Pro Fork — Master Plan

**Last updated:** 2026-09-18
**Current firmware:** `1.6.0-x4pro-r27`.
**Overall status:** Test hardware is **UC8179**, not SSD1677. r27 stores and shows up to 10 goal books on Habits. Sleep GPIO unchanged.

Living map of this fork: where it started, what is proven, what comes next. Firmware history lives in [CHANGELOG.md](CHANGELOG.md).

Device-specific notes (local paths, MAC addresses, USB logs from a single unit) stay in `NOTES.local.md`, which is gitignored. See [docs/local-notes.example.md](docs/local-notes.example.md).

Update this file when a build ships, a test finishes, or direction changes. Date the note.

---

## Where we started

The Xteink X4 Pro is an ESP32-S3 reader (4.3" 800×480, touch, dual frontlight, books on microSD). Stock CrossPoint already runs on it. This fork does not replace that brain — it hardens the parts that glitch on *this* hardware.

**Why a fork:** the Pro has extra hardware the original X3/X4 firmware was not designed around (frontlight, GT911 touch, Home key, different power wiring, 8 MB PSRAM). Sleep is the riskiest piece. Guessing at power pins can make it not wake, or hurt the screen.

**Repos**

| Role | Location |
|---|---|
| This fork | https://github.com/TropicalSoap/local-ereader-x4pro |
| Official CrossPoint | https://github.com/crosspoint-reader/crosspoint-reader (`upstream`) |

**Snapshot:** CrossPoint `develop` at `9d2f234e` (upstream 1.6.0), captured as commit `e72b4d90`. Fork work sits on top of that snapshot. GitHub Actions workflow files were omitted on the first push (token lacked `workflow` scope). Full upstream history remains on the `upstream` remote.

This is not a new reader. The goal is to make this one unbreakable: off means off, on means back to the book.

---

## Rules

1. **Reliability first.** Holes 1, 2, and 5 are proven on this Pro. Holes 3 and 4 wait for a real SD or huge-book failure. New features are in-bounds. Still no sleep GPIO changes.
2. **One hole at a time.** Sleep/wake is first. Do not start the next hole until the current one is proven on hardware.
3. **Evidence before power changes.** Logging is safe. Changing GPIO, rails, or wake wiring is not, until the diary from a Pro says we must.
4. **Do not use Settings → Check for updates** on a device running this fork. Upstream OTA is disabled in firmware as of r2; still do not use the official web flasher unless you mean to go back to stock.
5. **Plain-language updates** in this file. If a test is not run, it is not done.

A **hole** is something that already exists and can go wrong (won't wake, cold-boots instead of sleeping, battery dies overnight, crash with no note, SD freeze, dead-looking screen). A **feature** is something new. Features wait.

---

## What we shipped

First USB flash of this fork: **2026-09-05** as `1.6.0-x4pro-r1`. Details in [CHANGELOG.md](CHANGELOG.md).

| Date | Commit | What |
|---|---|---|
| 2026-09-04 | `e72b4d90` | Fork snapshot of CrossPoint 1.6.0 |
| 2026-09-04 | `6d0eff4a` | Sleep/wake diary → `/.crosspoint/sleep_trace.txt` (no GPIO/power changes) |
| 2026-09-04 | `747e137d` | SD mount retries (5×); **SD error, press to retry** instead of a freeze |
| 2026-09-04 | `14affca2` | Nothrow allocations so a fat EPUB / Wi-Fi session logs OOM instead of rebooting |
| 2026-09-04 | `5fc9263e` | Crash reports stream to SD and survive S3 memory panics |
| 2026-09-05 | `5e0b1002` | [CHANGELOG.md](CHANGELOG.md) for the first flashable build |
| 2026-09-05 | r1 | USB flash of `1.6.0-x4pro-r1` |
| 2026-09-05 | r2 | Block official GitHub OTA; daily-driver `x4pro` env; USB Drive Back-to-exit; atomic JSON + `.bak`; watchdog/brownout crash reports |
| 2026-09-05 | r3 | Page highlights, next book, frontlight persist, Pro refresh default |
| 2026-09-05 | r4 | Long-press-then-drag line highlights |
| 2026-09-05 | r5 | Multi-line / wrapped-sentence drag highlights |
| 2026-09-05 | r6 | Bootloop guard; on-page highlight marks; chapter search; highlights vault |
| 2026-09-05 | r7 | Blast-radius fixes: Pro default upload, OTA kill on all x4pro envs, BootGuard silent-restart skip, 750 ms highlight hold, page-quote invert, atomic vault |
| 2026-09-05 | r8 | Orbit HUD theme (chrome only). Existing settings keep the saved theme. |
| 2026-09-05 | r9 | Orbit chrome invert. Book stays paper unless Night mode. USB app-only flash. |
| 2026-09-05 | r10 | Orbit chrome is paper again. HUD chrome and no status-bar hairline stay. USB app-only flash. |
| 2026-09-05 | r11 | FAST page turns use SSD1677 0x1C DU (~85 ms). HALF cleanup still every 5 pages. USB app-only flash. |
| 2026-09-05 | r12 | FAST-DU kept. HALF clean capped to every 3 pages to cut ghosting. USB app-only flash. |
| 2026-09-06 | r13 | Boot dumps sleep diary tail + panel controller name over USB serial. Sleep GPIO still stock. |
| 2026-09-06 | r14 | NTP clock sync pets the loop WDT (r2) so status-bar "Sync clock now" does not reset. |
| 2026-09-13 | r15 | UC8179/UC8279 keep the saved Refresh Frequency. SSD1677 still caps HALF at 3. USB app-only flash. |
| 2026-09-13 | r16 | Boot dumps `/crash_report.txt` tail over USB. USB app-only flash. File present on this card. |
| 2026-09-14 | r17 | Recents list wraps titles (3 lines). No Next book on that screen. USB app-only flash. |
| 2026-09-14 | r18 | Page-turn reading log. USB app-only flash. Boot prints today's count. |
| 2026-09-14 | r19 | Orbit Home heatmap and Habits year grid. USB app-only flash. |
| 2026-09-14 | r20 | Book goals, pages/day, heatmap under Settings. USB app-only flash. |
| 2026-09-14 | r21 | USB boot prints the version at info. Crash-report reprint is the file head. Highlight/bookmark `.bak` load. Heatmap/goal picker holes. USB app-only flash. |
| 2026-09-14 | r22 | Panic boots dump then archive `/crash_report.txt`. Ordinary boots archive a leftover file without reprinting. Recovery is Down held at boot. BootGuard clears the book path on settle. USB app-only flash. |
| 2026-09-14 | r23 | Crash screen shows reset reason when the panic hook captured nothing (watchdog/brownout). USB app-only flash. |
| 2026-09-14 | r24 | Goal date keypad, daily goal bar, hide chapter title. USB app-only flash. |
| 2026-09-18 | r26 | CSS parse pets the loop WDT so a CSS-heavy EPUB does not TASK_WDT. USB app-only flash. |
| 2026-09-18 | r27 | Ten-book Habits roster. In git. Not flashed. Sleep GPIO unchanged. |

**On hardware now:** r26. Git is r27. Sleep wiring is still stock CrossPoint. Panel is UC8179. USB boot log names the build.

---

## Proven vs not proven

USB-connected power-button cycles on 2026-09-05 looked fast (about five sleeps, each wake in 1–4 seconds, USB dropped and came back). That is **not** enough. USB power can hide the real Pro bug.

| Test | Status | Notes |
|---|---|---|
| Flash this fork over USB | **Done** | 2026-09-05, esptool success, device came back |
| Sleep/wake with USB clip attached | **Pass (felt)** | ~5 fast cycles right after flash; USB dropped and returned in 1–4s |
| Sleep/wake **unplugged**, a bunch of times, same page | **Pass (felt)** | 2026-09-05: fast wake, no boot splash |
| Sleep unplugged, **plug in**, then wake | **Pass (felt)** | 2026-09-05. USB reappeared after the plug-in, then more sleep/wake reconnects |
| Sleep with clip on, **unplug**, then wake | **Pass (felt)** | 2026-09-14, owner on r16. Woke without a full reboot. |
| Overnight sleep, battery barely moves | **Pass** | 2026-09-06 on r12, again 2026-09-14 on r16 unplugged. Owner: morning wake looked good. |
| Read `/.crosspoint/sleep_trace.txt` | **Pass** | r13 USB dump. Many power wakes are `persisted=1` / `rst=8` / `cause=3` (EXT1). Flash/USB resets are `persisted=0` as expected. |
| Frontlight comes back the way you expect | **Pass (diary)** | Every dumped wake has `restore_light=1 light=1`. Lamp was on at sleep and came back on. |
| Status-bar clock sync (NTP) | **Pass** | 2026-09-06 on r14: Sync clock now completes; time shows on the bottom bar. r13 WDT reset (`rst=6`) is gone. |
| Forced crash leaves `crash_report.txt` | **Pass** | r16 USB dump printed `--- crash report ---` and a stack window (`0xA5A5A5A5` fill). File is at SD `/crash_report.txt`. r21 reprints the file **head** (version and reset reason) instead of that tail. |
| Official Check for updates cannot overwrite the fork | **In r2** | Needs flash + tap the menu once |
| USB Drive Back/Power exits while mounted | **Pass** | 2026-09-14, owner on r16. File Transfer → USB Drive, then Back. Left the drive screen. |
| Recovery picker (Down held at boot) | **Pass** | 2026-09-14, owner on r22. Down held at power-on opened the SD firmware picker. |

Unplugged sleep/wake, clip-unplug, overnight, and USB Drive Back are good enough to **use the reader**. Do **not** change sleep GPIO. SD retry and huge-book OOM wait for a real failure.

---

## Where we're going

Sequential. Do not skip ahead.

### Hole 1 — Sleep and wake — **proven**

Overnight unplugged, clip-unplug-while-asleep, and diary all pass on this Pro. Sleep GPIO stays stock.

Optional later: labeled Fast vs Half `8179_DRF` times, then maybe `tssetFast`. Do not port 0x1C.

### Hole 2 — Crashes leave a note

r1 streams panics. r2 also dumps watchdog, CPU lockup, and brownout. r16 printed the last ~2 KB of `/crash_report.txt` over USB after the panel comes up. r21 prints the first ~2 KB so a leftover stack dump does not hide the header. Proven on this Pro. The leftover file is on the card.

### Hole 3 — SD card recovers — **parked**

Retries are in r1. Prove it the next time a seated card actually fails. Do not reseat the card to force it.

### Hole 4 — Huge books — **parked**

Nothrow is in r1. Prove it the next time a fat EPUB would have rebooted. Do not hunt for one.

### Hole 5 — USB does not get stuck — **proven**

2026-09-14, owner on r16. File Transfer → USB Drive, then Back. Left the drive screen.

### Hole 6 — Screen chip

**Test unit is UC8179.** Boot 2026-09-06: NVS `hw_calib/screenType=1`, bus probe `VER=00 00 01 FF FF FLG=13`, `promoted SSD1677 -> UC8179 (LUT_VER=01)`, `Panel controller: UC8179`. Panel waits print `8179_PON` / `8179_DRF`. Keep runtime detection. FAST-DU stays SSD-only so it is inert here.

### After the holes — updates

- Pull official CrossPoint into this fork, keep our patches, USB-flash (normal path).
- r2 blocks Settings → Check for updates from downloading official firmware. The menu still opens an explanation. SD `.bin` install remains the on-device path.
- Later: point on-device OTA at this repo if we publish fork releases.

---

## How to flash this fork

Wake the reader, USB connected, cable into the computer that builds this repo.

Routine updates write **only the app** at `0x10000`. They must not rewrite the bootloader.

```sh
pio run -e x4pro -t upload
# or
./scripts/flash-app-only.sh
```

The computer should see `Espressif USB JTAG/serial debug unit` (`303a:1001`). **Do not unplug during a write.**

---

## Brick safety

A typical Pro is not USB-locked. The real safety net is: the chip still enumerates, so we can reflash.

**Do**

- Keep USB unlocked. Never run the CrossPoint “unlocker” on a unit that already enumerates.
- Flash app-only for routine updates (`scripts/flash-app-only.sh` or the x4pro upload script that strips bootloader/otadata).
- Keep restore images in `firmware-backups/` (gitignored `.bin` files): last app image, and a full 16 MB chip dump taken while it worked. Do not commit those bins — a full dump can contain NVS Wi-Fi credentials.
- If the screen looks dead: snap on USB, wake it, reflash the last app image.
- Recovery combo if it boots but the UI is stuck: hold **Down** at boot → SD firmware picker. Put a `firmware.bin` on the card.
- Leave sleep GPIO alone unless the diary from *this* unit says we must change it.

**Do not**

- Yank the cable while esptool is writing.
- Rewrite bootloader/otadata unless the chip will not enumerate and a full dump restore is the job.
- Tap official Check for updates, or use CrossPoint’s website flasher, unless you mean to go back to stock.

**Restore**

- App: `./scripts/flash-app-only.sh /dev/ttyACM0 firmware-backups/1.6.0-x4pro-r14-firmware.bin`
- Whole chip (last resort): see `firmware-backups/README.md`

---

## How to read the diary

On the SD card: `/.crosspoint/sleep_trace.txt`. r13 also prints the last ~2 KB of that file over USB at boot (`SLP` lines between `--- diary tail ---` and `--- diary end ---`). r16 started printing `/crash_report.txt` the same way. r21 prints the **head** of that file (`SYS` lines between `--- crash report ---` and `--- crash report end ---`) so leftover stack fill does not hide the version and reset reason. r21 also prints `CrossPoint 1.6.0-x4pro-r21` at info after the panel comes up. r22 prints that head only on a panic/WDT/brownout reboot, then renames the file to `/crash_report.prev.txt`. An ordinary boot archives a leftover file with one `archived crash report` line.

- Lines starting `S` = going to sleep (timeout, battery, Wi-Fi, light).
- Lines starting `W` = wake (reason, reset cause, `persisted=`, light, battery).
- `S ghost_wake=1` = power press was not held; it went back to sleep.

`persisted=1` is the line we want on a normal power-button wake. `persisted=0` plus a boot splash means it cold-booted.

If the reader crashes: `crash_report.txt` on the card.

---

## Decision log

Short dated notes so this file stays the history, not just the backlog.

- **2026-09-04** — Forked CrossPoint. Decided reliability over features. Sleep/wake is hole 1. Logging first; no GPIO guesses.
- **2026-09-04** — Shipped diary, SD retries, nothrow OOM, crash-report streaming in git. Built `x4pro` firmware.
- **2026-09-05** — Flashed r1 over USB. USB-attached sleep/wake looked fast (~5 cycles). Unplugged proof still outstanding. On-device OTA left pointed at official CrossPoint on purpose (do not use it).
- **2026-09-05** — This master plan added so the GitHub repo shows start → shipped → next.
- **2026-09-05** — Unplugged sleep/wake felt solid, no boot splash. Then sleep → plug in → wake: also fine. No firmware change. Still want overnight battery + diary file when easy.
- **2026-09-05** — r2 reliability pass in git: disable official OTA, quieter daily `x4pro` build (`x4pro_debug` for verbose serial), USB Drive always accepts Back, atomic persist + `.bak` fallback, watchdog/brownout write `crash_report.txt`. Flash next. Sleep GPIO still untouched.
- **2026-09-05** — Brick-risk pass: r2 is on the device. Routine PIO upload for x4pro is app-only (no bootloader rewrite). Local `firmware-backups/` holds the r2 app image plus a full chip dump. Recovery combo remains Down+Power.
- **2026-09-05** — r3: page highlights with canonical JSON + sidecar `.highlights.md`/`.json`; Next book in the reader menu and Recent list; persist live frontlight at sleep; Pro default refresh every 5 pages for new settings.
- **2026-09-05** — r4: long-press a word, drag along that line, lift to save. Swipes still page.
- **2026-09-05** — r5: the same hold-and-drag can cover wrapped sentences (several lines). Still this page only.
- **2026-09-05** — r6: 3 crash-boots of the same book skip auto-open; quotes invert on the page; Search this chapter; `/.crosspoint/highlights/all.md`.
- **2026-09-05** — r7: blast-radius fixes. Sleep GPIO still stock. Overnight battery still unproven.
- **2026-09-05** — r8: Orbit theme (HUD chrome on Lyra layout). Does not restyle the EPUB body. Pick it in Settings; saved theme is left alone.
- **2026-09-05** — r9 USB app-only flash. Wrote 5353088 bytes at `0x10000`, hash verified. Bootloader untouched.
- **2026-09-05** — r10 USB app-only flash. Orbit invert dropped. HUD chrome and the missing reader-bar hairline stay. Wrote 5352448 bytes at `0x10000`, hash verified.
- **2026-09-05** — r11 USB app-only flash. FAST-DU shortcut on. Wrote 5352528 bytes at `0x10000`, hash verified.
- **2026-09-05** — r12 USB app-only flash. HALF clean every 3 pages with fast-DU. Wrote 5352512 bytes at `0x10000`, hash verified.
- **2026-09-06** — Overnight unplugged sleep on r12 held battery. Still no diary file in hand. r13 dumps that tail over USB and names the panel chip. Sleep GPIO still untouched.
- **2026-09-06** — r13 USB app-only flash. Wrote 5353136 bytes at `0x10000`, hash verified. Bootloader untouched.
- **2026-09-06** — r13 serial dump: overnight sleep held; persisted wake confirmed. Power-button wakes in the tail are persisted. Panel is UC8179. FAST-DU 0x1C never applied on this glass.
- **2026-09-06** — Status-bar clock sync crashed. Diary already had `W reason=other rst=6` (ESP_RST_TASK_WDT). r2's loop WDT vs blocking NTP in `HalClock::syncFromNTP` / first Wi-Fi connect. r14 feeds the WDT and waits 15s. Sleep GPIO still untouched.
- **2026-09-06** — r14 USB app-only flash. Wrote 5353328 bytes at `0x10000`, hash verified. Bootloader untouched. Boot: `SDK RTC found`, panel UC8179.
- **2026-09-06** — r14 clock sync works. Time on the bottom status bar. No watchdog reboot.
- **2026-09-06** — Repo prepared for a public release: personal device notes moved out of git, README and templates retargeted at this fork.
- **2026-09-13** — r15 USB app-only flash. Wrote 5353328 bytes at `0x10000`, hash verified. Bootloader untouched. HALF cadence follows live `displayController`: SSD1677 still caps at 3 pages for 0x1C residual; UC8179/UC8279 honor the saved Refresh Frequency (default 5). Sleep GPIO unchanged.
- **2026-09-13** — Owner: r15 ghosts stay fine at the saved 5-page interval.
- **2026-09-13** — r16 USB app-only flash. Wrote 5353808 bytes at `0x10000`, hash verified. Boot dumps `/crash_report.txt` after the panel comes up. USB saw `--- crash report ---` plus a stack window. Sleep GPIO unchanged.
- **2026-09-14** — Owner on r16: overnight unplugged wake looked good, clip-unplug-while-asleep woke without a full reboot, USB Drive Back left the drive screen. Did not tap Check for updates. Holes 1, 2, and 5 proven. Holes 3 and 4 parked until a real failure. New features are in-bounds. Sleep GPIO unchanged.
- **2026-09-14** — r17 USB app-only flash. Recents list wraps titles to 3 lines and no longer shows Next book. Reader menu Next book stays. Sleep GPIO unchanged.
- **2026-09-14** — r18 USB app-only flash. Wrote 5356928 bytes at `0x10000`, hash verified. Boot: `SDK RTC found`, panel UC8179, `[READ] today 0 pages (ymd=20260913)`. No Home heatmap yet. Sleep GPIO unchanged.
- **2026-09-14** — r19 USB app-only flash. Wrote 5359440 bytes at `0x10000`, hash verified. Orbit Home heatmap and Habits year grid. Sleep GPIO unchanged.
- **2026-09-14** — r20 USB app-only flash. Wrote 5370208 bytes at `0x10000`, hash verified. Book goals on Habits and reader menu. Heatmap under Settings. Sleep GPIO unchanged.
- **2026-09-14** — USB dump of r20: panel UC8179, persisted power wakes, leftover crash-report **tail** (`0xA5A5A5A5`), no version line at info. r21 prints the version, dumps the crash-report head, holds CDC during the burst, loads highlight/bookmark `.bak`, and fixes heatmap/goal-picker holes. Sleep GPIO unchanged.
- **2026-09-14** — r21 USB app-only flash. Wrote 5377520 bytes at `0x10000`, hash verified. Boot: `CrossPoint 1.6.0-x4pro-r21`, panel UC8179, diary end intact, crash-report head `CrossPoint version: 1.6.0-x4pro-r20` / `Reset reason: TASK_WDT`, `[READ] today 4 pages`. Sleep GPIO unchanged.
- **2026-09-14** — r22 in git. Ordinary boot archives leftover `/crash_report.txt` instead of reprinting the r20 TASK_WDT. Recovery no longer requires wake class PowerButton. BootGuard settle clears `bootGuardBook`. Sleep GPIO unchanged. Wi-Fi Check for updates already disabled, not retested.
- **2026-09-14** — r22 USB app-only flash. Wrote 5377696 bytes at `0x10000`, hash verified. Boot: `CrossPoint 1.6.0-x4pro-r22`, panel UC8179, diary end intact, no `TASK_WDT` reprint, `[READ] today 4 pages`. Recovery Down-held not hardware-tested this flash. Sleep GPIO unchanged.
- **2026-09-14** — Owner on r22: Down held at power-on opened the SD firmware picker. Recovery proven. Next hole: crash screen showed "(No reason was recorded)" for a watchdog. r23 shows the reset reason instead.
- **2026-09-14** — r23 USB app-only flash. Wrote 5377776 bytes at `0x10000`, hash verified. Boot: `CrossPoint 1.6.0-x4pro-r23`, panel UC8179. Crash screen not panic-tested this flash. Sleep GPIO unchanged.
- **2026-09-14** — r24 in git. Goal date keypad, daily goal bar, status-bar title Book/Hide only (stored chapter loads as hide). Not flashed. Sleep GPIO unchanged.

---

## How we update this file

When we do more work:

1. Change the **Last updated** date and **Overall status** at the top.
2. Move items between **Proven vs not proven** (never mark a test done that was not run on a Pro).
3. Add a row to **What we shipped** and a matching [CHANGELOG.md](CHANGELOG.md) entry if firmware changed.
4. Append a **Decision log** line with the date.
5. Commit and push to `main`.

Do not rewrite history to make old tests look finished. Strike or date-correct if we were wrong.
