# Changelog

Notable changes in this Xteink X4 Pro fork of CrossPoint Reader. Project status, tests, and the ordered hole list live in [MASTER_PLAN.md](MASTER_PLAN.md).

Baseline: CrossPoint `develop` at `9d2f234e` (upstream 1.6.0). Current firmware version string: `1.6.5-x4pro-r40`.

## [1.6.5-x4pro-r40] — 2026-09-25

### Dev cycle stays awake

- Today's remaining pages follow device flips. A forward turn adds one. A back turn subtracts one and stops at zero. A skip or a chapter jump does not change that count.
- The `x4pro` and `x4pro_debug` builds do not use the screen timeout. The power button can still sleep the reader. `x4pro_release` follows the saved timer.
- `CMD:CONTINUE` leaves the crash screen. `CMD:SCREENSHOT` still returns the frame that is up, including that crash screen. Sleep GPIO is unchanged.

## [1.6.0-x4pro-r38] — 2026-09-25

### Serial screenshot sends the whole frame

- `CMD:SCREENSHOT` used the 1 ms log timeout. The USB serial ring is 256 bytes, so the write returned after one ring and the command printed `SCREENSHOT_END`.
- The command now uses the same dump timeout as the crash log and keeps writing until the frame is queued. `SCREENSHOT_END` includes the byte count. Sleep GPIO is unchanged.

These builds do **not** change sleep GPIO, power rails, or wake wiring. Sleep/wake is logged first so we can watch this unit before touching power.

## [1.6.0-x4pro-r37] — 2026-09-23

### Watchdog resets during long work

- The sleep diary on this Pro shows repeated `rst=6` task-watchdog resets. `delay()` does not feed that watchdog.
- The library rebuild now feeds it. A panel BUSY wait does too, and a UC8179 wait gives up after 15 seconds instead of sitting there until the watchdog fires.
- This unit's UC8179 panel runs at 16 MHz, the driver's own rate. SSD1677 stays at 20 MHz.

## [1.6.0-x4pro-r36] — 2026-09-23

### Three abstract sleep stills

- The built-in sleep screen no longer draws a title or the CrossPoint name.
- Each sleep advances to the next of three stills. The orbit puts the hour on the outer ring and the minute on the inner ring. The horizon walks one disc across the day and grows a stem for the minute. The phase fills an arc for the minute and parks a disc for the hour.
- Still one white field, solid black, one HALF refresh. Sleep GPIO is unchanged.

## [1.6.0-x4pro-r35] — 2026-09-23

### Sleep is a white orbit

- The built-in sleep screen is a white field, two black rings, and a solid disc. The current book title and the clock are drawn once, in solid black.
- Dark no longer inverts the panel. A black field left overnight is what ghosts on this glass. Gray is not used. The image is one HALF refresh, then the panel powers down as before. Sleep GPIO is unchanged.

## [1.6.0-x4pro-r34] — 2026-09-23

### Crash logs stay out of the library

- `crash_report.txt` and `crash_report.prev.txt` are not books. The library index skips them, and the shelf leaves them at the card root. Opening the library rebuilds the index once so copies already listed drop off.

### Set Goal sits off the bottom edge

- The Set Goal row on Habits keeps one theme gap above the bottom hint band.

## [1.6.0-x4pro-r33] — 2026-09-23

### One reading face, no text anti-aliasing

- Noto Sans at 12, 14, 16, and 18 pt is gone. Books use Noto Serif. A saved Sans choice comes back as Serif. Menus stay on Ubuntu. An SD card font still works.
- Text anti-aliasing is gone, including the setting. A text page is drawn once. A page with a picture still sends the gray planes for that picture.

## [1.6.0-x4pro-r32] — 2026-09-23

### English only in the image

- The firmware compiles English UI strings. A saved language that is not in the build shows English. The saved value is left in place.
- Hyphenation patterns other than English are left out. English hyphenation still works. Hyphenation stays off unless you turn it on. A non-English book breaks on spaces and on hyphens already in the word.

## [1.6.0-x4pro-r31] — 2026-09-23

### Faster page turns, immediate Home tap

- The X4 Pro display SPI clock is 20 MHz again. The merged SDK pin had dropped it to 10 MHz. An anti-aliased page uploads 192000 bytes of plane data. That upload is 76.8 ms at 20 MHz and 153.6 ms at 10 MHz.
- Home double-tap defaults to Ignore, so a tap goes Home on release. Power double-click still toggles the frontlight. A saved r30 frontlight double-tap is folded back to Ignore once. Set it again under Controls if you want the wait.

## [1.6.0-x4pro-r30] — 2026-09-23

### Upstream CrossPoint develop, on this Pro

- Reading, library, and clock changes from CrossPoint `develop` at `038d615f` are in this build. That includes word and character spacing, the library screen, Cover Grid, and timezone settings.
- Shelf, highlight delete, Habits, and Orbit stay. Orbit remains theme index 4. Cover Grid is index 5, so a saved Orbit setting stays Orbit.
- On a touch device, leaving Wi-Fi still stops the radio in place instead of rebooting. Clock sync still feeds the loop watchdog. Routine USB updates stay app-only.
- The FreeInk SDK pin moved forward to `deb62ab`, the pin current CrossPoint uses. That pin already contained this fork's previous SDK commit.

## [1.6.0-x4pro-r29] — 2026-09-21

### The reader shelves the card

- Books sitting on the SD root move into `/Books`. A name that is already there becomes `Title (2).epub`. Books you already put in a folder stay there. `/Read` is unchanged.
- Highlight files next to a book are copied into `/.crosspoint/highlights/` when that store does not already have them, then removed. New highlights are not written beside the book. The combined list stays at `/.crosspoint/highlights/all.md`.
- The file list skips `*.highlights.md` and `*.highlights.json`. Sleep GPIO is unchanged.

## [1.6.0-x4pro-r28] — 2026-09-21

### Delete a painted highlight

Long-press a painted highlight and choose Delete or Cancel. A long-press on ordinary text still drags a new highlight. Sleep GPIO is unchanged.

## [1.6.0-x4pro-r27] — 2026-09-18

### Ten-book Habits roster

- Habits stores and shows up to 10 goal books. Portrait 800-tall fits all 10 as one-line rows. Shorter pages slide a window and draw `STR_GOAL_OF` (`%u of %u`) under the list.
- Set Goal opens a book list (recents, then other goals). It no longer always binds the last-opened book.
- Empty Habits does not reserve five blank slots. The heatmap can use its cap. Sleep GPIO unchanged.

## [1.6.0-x4pro-r26] — 2026-09-18

### CSS parse feeds the loop watchdog

- Opening a CSS-heavy EPUB could TASK_WDT inside `CssParser::loadFromStream`. The rule-store cap (619 rules on this crash) does not stop the rest of the stylesheet walk.
- Each 512-byte CSS read, and each stylesheet in `parseCssFiles`, now calls `resetTaskWatchdogIfSubscribed()`. Sleep GPIO unchanged.

## [1.6.0-x4pro-r24] — 2026-09-14

### Goal date keypad, daily bar, hide chapter title

- Goal date picker types YYYY / MM / DD on a 12-key pad. GPIO boards still step a field with Up/Down and switch fields with Left/Right.
- The reader draws a 4 px daily goal bar at the physical bottom when the open book has a pace. Viewport height includes that bar so it cannot cover text.
- Status bar title is Book or Hide. Stored chapter (1) loads as hide. Sleep GPIO unchanged.

## [1.6.0-x4pro-r23] — 2026-09-14

### Crash screen shows watchdog reason

- A watchdog or brownout reboot with no panic hook used to show "(No reason was recorded)" on the crash screen. The screen now shows the reset reason (`TASK_WDT`, `BROWNOUT`, …), matching `/crash_report.txt`. USB logs `crash screen: …`. Recovery Down-at-boot is proven on this Pro. Sleep GPIO unchanged.

## [1.6.0-x4pro-r22] — 2026-09-14

### Crash reprint, recovery, BootGuard

- USB prints `/crash_report.txt` only on a panic/WDT/brownout reboot, then renames it to `/crash_report.prev.txt`. A leftover r20 watchdog file is archived on the next ordinary boot instead of reprinted forever.
- Recovery (SD firmware picker) is Down held at boot. It no longer requires the wake class to be PowerButton, so a USB or panic reset can still reach the picker.
- BootGuard clears the book path when a reader page settles. A later Wi-Fi or clock watchdog does not count against the last book. Sleep GPIO unchanged.

## [1.6.0-x4pro-r21] — 2026-09-14

### USB boot identity and persistence holes

- After the panel comes up, boot prints `CrossPoint 1.6.0-x4pro-r21` at info so a USB session can name the build. Daily-driver `x4pro` never printed the version (`LOG_DBG` only).
- `/crash_report.txt` reprint is the file head (version, reset reason, panic line), not the last 2 KB of stack fill. A leftover r16 dump no longer floods USB with `0xA5A5A5A5`.
- Diary and crash reprints hold the USB CDC TX timeout for the burst, then restore the 1 ms loop timeout, so those lines stay intact.
- Highlights and bookmarks load `path.bak` when the live JSON is missing or corrupt, then rewrite the primary. Sleep GPIO unchanged.

### Habits and heatmap

- Goal date picker opens on the book's current due date, not always today plus 10.
- Habits does not invent a daily pace when the clock has no date.
- Heatmap empty days are outlines. Today's thicker box stays on the screen. No grid is drawn when leftover height is too small (landscape overlap).

## [1.6.0-x4pro-r20] — 2026-09-14

### Book goals and Home layout

- Habits can set a finish date per book: in N days, or by a calendar date. Each book keeps its own pace.
- Reader menu has Set goal (N days) for the open book. One notice when that book's today pages are done. One notice when that book is done.
- Orbit Home: continue reading, then a one-month Habits strip, then Browse / Recents / File transfer / Settings at the bottom. Sleep GPIO unchanged.

## [1.6.0-x4pro-r19] — 2026-09-14

### Reading heatmap

- Orbit Home shrinks the cover and draws a week strip of days you turned pages. Empty days are outlines. Today has a thicker box. Tap the strip, or Habits in the menu, for a year grid.
- No clock date still shows a one-line hint, not fake squares.
- Book goals are not in this build. Sleep GPIO unchanged.

## [1.6.0-x4pro-r18] — 2026-09-14

### Reading log

- Page turns in a book count toward today in `/.crosspoint/reading_log.json`.
- Boot prints `READ today N pages` when the clock date is sane.
- No Home heatmap yet. Sleep GPIO unchanged.

## [1.6.0-x4pro-r17] — 2026-09-14

### Recents list titles

- Recent Books wraps each title up to 3 lines. The author stays on the line below.
- The row no longer shows Next book. That stays in the reader menu.
- Sleep GPIO unchanged.

## [1.6.0-x4pro-r16] — 2026-09-13

### Crash report tail over USB

- On boot, after the panel comes up, the last ~2 KB of `/crash_report.txt` prints at info (`SYS`) so a USB session can confirm a panic dump without File Transfer.
- `HalSystem::checkPanic()` still writes the file. This only reads it.
- Sleep GPIO unchanged.

## [1.6.0-x4pro-r15] — 2026-09-13

### UC8179 keeps the saved refresh frequency

- UC8179 and UC8279 honor Display → Refresh Frequency (default REFRESH_5 = 5 pages). The 3-page HALF cap was for SSD1677 0x1C residual and no longer follows the FAST-DU compile flag.
- SSD1677-batch Pros still clean every 3 pages.
- Sleep GPIO unchanged.

## [1.6.0-x4pro-r14] — 2026-09-06

### Clock sync no longer watchdog-resets

- NTP wait pets the loop-task watchdog r2 enabled. "Sync clock now" and the first Wi-Fi connect used to block `loop()` for ~5s unfed and reset the chip (`rst=6`).
- Wait window is 15s so a slow `pool.ntp.org` can finish. Forced resync stops a stale SNTP session first.
- This Pro's BM8563 RTC is present; the reader status-bar clock is the bottom bar, left or right.

## [1.6.0-x4pro-r13] — 2026-09-06

### Sleep diary and panel over USB

- On boot, the last ~2 KB of `/.crosspoint/sleep_trace.txt` prints at info (`SLP`) so a USB session can confirm overnight `persisted=` without File Transfer.
- Boot also prints the detected panel controller (`SSD1677` / `UC8179` / `UC8279`). FAST-DU only applies to SSD1677.

## [1.6.0-x4pro-r12] — 2026-09-05

### Less fast-DU ghosting

- FAST page turns stay on the ~85 ms 0x1C path.
- HALF cleanup now runs every 3 pages (was 5) while that shortcut is on. Setting "1 page" still cleans every page. Never is still never.

## [1.6.0-x4pro-r11] — 2026-09-05

### Faster FAST refreshes

- X4 Pro FAST page turns use the SSD1677 0x1C differential update (~85 ms) instead of the stock 0xFC partial (~500 ms).
- HALF cleanup still runs on the Refresh Frequency setting (this unit's default is every 5 pages).
- If a long session ghosts, turn Refresh Frequency down or say so and we revert the shortcut.

## [1.6.0-x4pro-r10] — 2026-09-05

### Orbit stays paper

- Orbit chrome is light again. HUD frames, invert selection, 5-cell battery, and cover reticle stay.
- The reader status bar still has no 2px hairline.
- Night mode is the only invert.

## [1.6.0-x4pro-r9] — 2026-09-05

### Orbit dark chrome

- Orbit menus and other chrome invert the e-ink output. The book page stays paper unless Night mode is on.
- Night mode plus Orbit stays inverted on chrome.
- Sleep stays paper.
- The frontlight panel keeps the screen underneath. A book stays paper. Home stays chrome.
- QR codes and the bitmap viewer stay paper so modules and photos do not go negative.
- Home covers invert with the rest of the chrome.
- The reader status bar no longer draws a 2px Orbit hairline.

## [1.6.0-x4pro-r8] — 2026-09-05

### Orbit theme

- New UI theme **Orbit**: Lyra’s layout with HUD chrome (hairline frames, invert selection, 2px rules, 5-cell battery, cover reticle).
- Book page, fonts, and highlights are unchanged.
- Settings → Display → UI Theme → Orbit. Saved `uiTheme` is not rewritten; this unit stays on Lyra until that pick. New Pro settings default to Orbit.

## [1.6.0-x4pro-r7] — 2026-09-05

### Blast-radius fixes

- Bare `pio run -t upload` now targets the Pro and still strips bootloader/otadata. App-only flash refuses a file bigger than the app partition (so a 16 MB dump cannot be aimed at `0x10000`).
- GitHub OTA is disabled on every x4pro env, including gh_release.
- BootGuard skip also applies to silent restart back into a book. Tapping Recents does not add strikes.
- Line-highlight hold is 750 ms, past the 700 ms swipe window, so a slow swipe cannot also become a highlight.
- On-page invert matches both drag quotes and whole-page quotes (punctuation included).
- Highlight vault/sidecars write through a temp file. JSON sibling paths allow longer book paths.

## [1.6.0-x4pro-r6] — 2026-09-05

### Bootloop guard

- If the same book crash-boots three times in a row, the next auto-open goes to Home instead of looping.
- Recents / file browser can still open it. A successful page paint clears the count.
- Home (and the crash screen) explain the skip.

### Highlights on the page

- Saved drag quotes invert on the page when you come back to them.

### Search this chapter

- Reader menu **Search**. Type a word or phrase; jumps to the first match in the current chapter.

### One highlights notebook

- `/.crosspoint/highlights/all.md` lists every book's quotes for Obsidian / backup.

## [1.6.0-x4pro-r5] — 2026-09-05

### Drag highlights across wrapped sentences

- Long-press a word, then drag in reading order. Selection can cover several lines of a sentence.
- Each wrapped row inverts as its own bar. Lift to save. Back cancels. A quick swipe still turns the page.
- Quote cap raised to 480 characters so a wrapped sentence is not clipped.

## [1.6.0-x4pro-r4] — 2026-09-05

### Drag to highlight a line

- Long-press a word (hold still ~half a second), then drag along **that line**.
- Lift to save. Back cancels. A quick swipe still turns the page.
- Same sidecar files as page highlights.

## [1.6.0-x4pro-r3] — 2026-09-05

Reading features. Sleep GPIO still unchanged.

### Highlights you own

- Reader menu: **Highlight this page** saves the visible text. Toggle again to remove.
- **Highlights** lists them; tap to jump, hold to delete.
- Stored under `/.crosspoint/highlights/` (atomic JSON) and copied next to the book as `.highlights.json` and `.highlights.md` for Obsidian / backup.
- Cap 80 highlights per book. Sidecar write failure does not drop the canonical copy.

### Next book / series

- Reader menu **Next book** opens the next file in the same folder (natural sort: `DCC #1` then `#2`).
- Recent Books shows `Next: …` on the subtitle when a successor exists.

### Pro reading feel

- Sleep now writes the live frontlight on/off into settings so wake can restore the lamp you actually left.
- New Pro installs default **Refresh Frequency** to every 5 pages (cleaner glyphs). Existing `settings.json` keeps your current value — set Display → Refresh Frequency → 5 pages if you want the cleaner cycle.

## [1.6.0-x4pro-r2] — 2026-09-05

Daily-driver reliability pass. Still no sleep GPIO changes.

### Official Wi-Fi updates blocked

- Settings → Check for updates no longer downloads CrossPoint GitHub releases (that would wipe this fork).
- The screen explains: flash over USB, or use SD firmware update.
- SD card `.bin` install is unchanged.

### Daily-driver build

- `pio run -e x4pro` is now LOG_LEVEL=1 (info), no wait-for-USB delay. CDC still tears down on sleep.
- `pio run -e x4pro_debug` keeps the verbose serial profile from r1.

### USB Drive cannot wedge the reader

- Back, Power, or Home exit USB Drive even while the computer still has the card mounted.
- Exit asks the host to disconnect, then reboots Home.
- On-screen hint mentions Back.

### Settings and progress survive a crash mid-save

- `settings.json`, `state.json`, and the other `/.crosspoint/*.json` stores write to `.tmp`, keep `.bak`, then rename into place.
- If the live file is missing or corrupt, the last good `.bak` is loaded and rewritten.

### Lockups leave a crash report

- Watchdog, CPU lockup, and brownout reboots write `crash_report.txt` even when the panic hook did not run (reset reason + last logs).
- The main loop task watchdog is enabled so a hung `loop()` resets into that path.

## [1.6.0-x4pro-r1] — 2026-09-04

### Sleep and wake diary

- On every sleep and wake, the firmware appends one line to `/.crosspoint/sleep_trace.txt` on the SD card and prints the same line over USB serial (`SLP`).
- Sleep lines include timeout vs button, battery, Wi-Fi, and frontlight state.
- Wake lines include reason (`power` / `flash` / `usb` / `other`), reset cause, whether the power button was held, and whether the frontlight was restored.
- Ghost wakes (power button not held through verification) are recorded as `S ghost_wake=1` before the device goes back to sleep.
- The file rotates if it grows past 48 KB. This is diagnostics only; it does not change how the Pro sleeps.

### SD card boot

- Mounting the SD card now tries five times, with a shutdown and increasing delay between attempts, instead of freezing on the first failure.
- If it still fails, the screen says **SD error, press to retry**. A button press or tap restarts so a seated card can recover without a USB flash.

### Large books and Wi-Fi (out-of-memory)

- Book load, images, covers, chapter HTML, and the web server now use nothrow allocation helpers.
- A fat EPUB or a busy Wi-Fi session logs OOM and continues instead of calling `abort()` and rebooting.

### Crash reports

- `crash_report.txt` on the SD card is streamed in pieces instead of built as one giant string, so an ESP32-S3 memory panic can still leave a report.
- Reports include board name, PSRAM, and heap, plus task stacks that live in PSRAM.
- The crash screen itself is allocated with nothrow so a second OOM does not hide the first crash.

## Install on this Pro

1. Wake the reader and snap on the magnetic USB adapter.
2. Confirm the computer sees `Espressif USB JTAG/serial debug unit` on `/dev/ttyACM0`.
3. From this repo:

```sh
pio run -e x4pro -t upload --upload-port /dev/ttyACM0
# app-only (does not rewrite bootloader):
./scripts/flash-app-only.sh /dev/ttyACM0
```

After flash, sleep and wake a few times, then check `/.crosspoint/sleep_trace.txt` on the SD card. If the reader crashes, look for `crash_report.txt` on the card.
