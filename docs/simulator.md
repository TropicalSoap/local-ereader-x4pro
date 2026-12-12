# Host UI simulator

`pio run -e sim` builds a Linux x86_64 program that runs the Aurelius UI against a fake HAL in `lib/hal/host`. There is no SDL and no device. The panel is the UC8179 framebuffer, 800×480, one bit per pixel, packed the same way as the firmware. The default logical UI is portrait (480×800), rotated into that physical buffer. A `screenshot` writes a grayscale PNG in the reader's logical orientation, so the default portrait UI is a 480×800 image. `screenshot raw` writes the physical 800×480 buffer with no rotation.

The fake HAL provides:

- the display framebuffer
- the seven buttons (back, confirm, left, right, up, down, power)
- a single-finger tap
- an SD card rooted at a host folder (`AURELIUS_SIM_SD`, default `sim-sd/`)
- the host clock
- a fixed battery reading (82%, or `AURELIUS_SIM_BATTERY`)
- a frontlight whose level is remembered and does not change the panel
- an optional refresh hold: `AURELIUS_SIM_REFRESH_MS` keeps each display update busy for that long, as a panel refresh holds the render task

## Ubuntu packages

```bash
sudo apt-get install -y python3 python3-pip python3-venv build-essential zlib1g-dev
python3 -m pip install --user platformio
```

`zlib1g-dev` is required. `sim/PngWrite.cpp` includes `zlib.h` and links `libz` to compress screenshot PNGs.

`pio` must be on `PATH` (typically `~/.local/bin`).

## Build and run

```bash
pio run -e sim
./scripts/sim-run.sh
```

`scripts/sim-run.sh` resets `sim-sd/`, copies `test/fixtures/books/pride-and-prejudice-sample.epub` (the public-domain 1813 opening), and runs every script in `scripts/sim/scenarios/`. PNGs land in `sim-out/`. One script:

```bash
./scripts/sim-run.sh scripts/sim/scenarios/01-boot-home.txt
```

Override the binary, card, or output directory with `AURELIUS_SIM_BIN`, `AURELIUS_SIM_SD`, and `AURELIUS_SIM_OUT`.

Stdin commands, one per line (`#` comments are ignored):

| Command | Effect |
| --- | --- |
| `press up` / `down` / `left` / `right` / `confirm` / `back` / `power` | Click that button |
| `tap x y` | Tap a logical point (the orientation the UI is drawing in) |
| `swipe x1 y1 x2 y2` | Finger down at (x1,y1), move to (x2,y2), then lift (same logical coords as `tap`) |
| `wait ms` | Pause, then let the UI loop run |
| `idle ms` | Keep the UI loop running until no frame was presented and no render held the lock for `ms` (gives up after 30 s) |
| `hold button ms` | Hold a button down for `ms` while the loop runs, then release it (`hold power 1500` reaches the sleep path) |
| `heap` | Print the host heap bytes in use (`mallinfo2().uordblks`) to stderr as `sim: heap N` |
| `screenshot path.png` | Write a PNG in the reader's logical orientation (portrait 480×800 by default) |
| `screenshot raw path.png` | Write the raw physical framebuffer (800×480, no rotation) |
| `quit` | Exit |

`screenshot` waits until the current frame has been presented, up to 30 seconds.

## Layout check

Each logical `screenshot path.png` also writes `path.layout.json`: every outermost `GfxRenderer` draw call in that frame, in draw order, with its bounds, its clip rect, and for text the ink box of every glyph. The hooks live behind `AURELIUS_HOST_SIM` in `lib/GfxRenderer/LayoutProbe.h`, so device builds do not contain them. `AURELIUS_SIM_LAYOUT=0` turns the dump off.

`scripts/sim/layoutcheck.py FRAME.layout.json|DIR` fails when visible text collides with other text, a line, a stroke, or an image; sits on a fill of its own color; crosses a fill's edge onto a background of its own color; is cut by the screen edge or a clip rect; or is partly hidden by a fill drawn later. Images fail when clipped, partly covered, or overlapping another image. A framed panel such as a popup may cover what is under it. `scripts/sim-run.sh` runs the check on every frame it captures.

## Coverage sweep

`python3 scripts/sim/sweep.py` runs every case in `scripts/sim/sweep_cases.py` on a fresh card built by `scripts/sim/fixtures.py` (empty, one sample, the twelve-book grid, long titles, no covers, forty books). Each captured frame must pass the layout check and its own expectations: which activity is on screen, text that must be visible, and a visible selection where the screen takes input. Cases cover the shelf, History, Device, the Files door and file browser, every Settings row opened and closed with Back, and the reader with both menu styles in all four orientations at 12, 14, 16, and 18 pt and every line spacing. Frames and `summary.json` land in `sim-out/sweep/`. Pass name prefixes to run a subset (`sweep.py reader- home-`). `sweep.py --explore LIBRARY "press down" "tap 360 772"` prints the activity and the visible text after each step.

A case can set environment variables for its run, and a shot can require an exact number of cover selection frames (`framed=1`). `home-race` uses both: it moves and confirms while `AURELIUS_SIM_REFRESH_MS=400` holds each refresh, and the shelf must end with one framed cover and an open book. `home-buttons` reaches every shelf action with buttons alone. The `panel-*` cases cover the Now reading panel: nothing opened, a pace from a reading log written with dates relative to the sim's UTC day, no history, long titles, a TXT book, and opening the book from the panel by button and by tap (`same_as` the page it was left on); `framed_at` pins the one selection frame's corner.

## Loop cost

Run `python3 scripts/sim/bench.py --a <binA> --b <binB> --runs 5 --workload home|reader|all`. The command prints a verdict table and writes `sim-out/bench/results.json`.

Each run builds a fresh card with `scripts/sim/fixtures.py`. Home uses the `grid` library. It boots to the shelf, walks the grid 40 times with `right`, `down`, `left`, and `up`, then opens and closes Settings 10 times with `tap 360 772` and two `press back` commands. Reader uses one generated book with a single long chapter, because the grid epubs are too short for 60 page turns. It opens that book, turns 60 pages with `press right`, and opens and closes the toolbar 10 times with `press confirm` and `press back`. Fixed `wait` commands give the render task time to finish. The measured number is process user plus system CPU from `os.wait4`. The waits dominate wall time, so wall time is not the result. The script also reports the median of the `Time = N ms from clearScreen to displayBuffer` log. That timer steps in 1 ms.

The script sets `AURELIUS_SIM_LAYOUT=0` so the layout probe stays off. A run that never prints `sim: quit`, or whose last screenshot is the wrong screen, is an error. The binaries alternate. When the ranges overlap, the verdict is no measurable difference. This does not model e-ink refresh time.

## Scenarios

- `scripts/sim/scenarios/01-boot-home.txt` — cover grid, each Settings tab, History, Device, Files and Books, the reader with two page turns, then back to the shelf.
- `scripts/sim/scenarios/02-read-settings-files.txt` — the same path on a fresh card.
- `03` through `05` lock the shelf, the History and Device gaps, and reading progress. `11-grid` locks selection, the progress meter, and a generated cover. `13-carousel-swipe-goals` locks carousel swipe, the Goals action-bar button, hold-to-scroll, and notch-free chrome. Each of those has a `check.py`. A wrong screen fails the run.

On the shelf, `tap 360 772` opens Settings (the right third of the bottom bar). The middle third (`tap 240 772`) opens Goals; the left third opens Files. Confirm while the tab bar is focused steps Display, Reader, Controls, then System. A short Right walks the rows and opens Sleep Screen. Back on the tab bar returns to the shelf. History is the left half of the header (`x < 240` and `y < 56`). With buttons, Up from the first row of covers selects that header; Down from the last row selects the Now reading panel (once a book has been opened), then the bar. The Files door's first row is Recent; Down then Confirm opens the SD card, and the next Confirm enters `Books/`.

## Reliability soak

`python3 scripts/sim/soak.py` boots the sim against one grid card, drives the shelf, the reader, Settings, History, and Files, then runs `hold power 2000` and quits. That hold is the real `enterDeepSleep()` path. The host `startDeepSleep()` returns, so the next command can still screenshot the sleep activity and quit. The card stays on disk. The next session sets `AURELIUS_SIM_WAKEUP=power`, and `getWakeupReason()` returns a power-button wake so `setup()` takes its persisted-sleep path. A reader that slept resumes in `EpubReader`.

`--quick` is a shorter run for a CI-like check. `--seed` fixes the random page counts. Frames and per-session logs land in `sim-out/soak/`. The summary line is `soak: S sessions, A actions, F failures, heap slope X B/cycle`. A missed screen change, a missed `sim: quit`, a reading log that did not move, or a heap slope above the budget in `scripts/sim/soak.py` exits non-zero.

The heap sample is `heap` on the shelf after each return from the reader. `mallinfo2().uordblks` is the bytes in use. The slope is a least-squares fit over those checkpoints after a short warm-up.

## What this does not emulate

- Power rails and a sleep GPIO. `hold power 2000` still enters `enterDeepSleep()`, and `AURELIUS_SIM_WAKEUP=power` selects the power-button wake reason. The host does not cut power.
- E-ink timing. Refreshes complete immediately unless `AURELIUS_SIM_REFRESH_MS` holds them. There is no BUSY pin, waveform, ghosting, or partial-update latency.
- Wi-Fi, TLS, and HTTP. `SecureHttpClient` fails every request. OPDS, KOReader sync, and web setup cannot reach a network.
- USB mass storage and the USB-connected GPIO.
- The IMU. Tilt page-turn never fires.
- A battery fuel gauge or RTC chip. The clock is the host clock. The percentage stays at 82% unless `AURELIUS_SIM_BATTERY` is set.
- The frontlight LEDs and the touch controller. A tap is one synthesized point with no swipe, palm rejection, or GT911 noise.
- OTA partitions, flashing, and the recovery bootloader. This fork does not perform official GitHub OTA; the simulator does not add it.
