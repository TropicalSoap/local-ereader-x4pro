#!/usr/bin/env python3
"""Cost of the first reader-menu open in a big /Books folder.

The reader menu's "Next book" entry needs the next file in the book's folder,
which takes a scan of the whole folder (one SD open per entry). This puts the
sample in /Books with N filler books beside it, boots straight into the
reader, idles on the page, then opens the menu and reports:

  - where the folder scan ran (idle = while reading, menu = on the open)
  - the SD opens in the menu-open frame (from the AURELIUS_PERF frame log)
  - that the menu still offers the next book

  AURELIUS_SIM_BIN=.pio/build/sim/program python3 scripts/sim/menuopen.py [N]
"""

import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_MENUOPEN_OUT", ROOT / "sim-out" / "menuopen"))
SAMPLE = ROOT / "test" / "fixtures" / "books" / "pride-and-prejudice-sample.epub"
STYLE = int(os.environ.get("AURELIUS_STYLE", "0"))
# Strict mode (the default) fails unless the scan ran while idle.
EXPECT_IDLE = os.environ.get("AURELIUS_MENUOPEN_EXPECT_IDLE", "1") == "1"

# "idle" keeps the reader loop running (a plain "wait" pauses it).
SCRIPT = """idle 2500
screenshot page.png
idle 2500
press confirm
wait 900
screenshot menu.png
quit
"""


def build_card(card, fillers):
    shutil.rmtree(card, ignore_errors=True)
    books = card / "Books"
    books.mkdir(parents=True)
    (card / ".crosspoint").mkdir()
    shutil.copy(SAMPLE, books / SAMPLE.name)
    for i in range(fillers):
        (books / f"shelf-filler-{i:04d}.txt").write_text(f"Filler book {i}.\n")
    settings = {"uiTheme": 6, "aureliusStyle": STYLE, "aureliusThemeMigrated": 1, "readerMenuStyle": 0}
    (card / ".crosspoint" / "settings.json").write_text(json.dumps(settings))
    state = {"openEpubPath": f"/Books/{SAMPLE.name}", "lastSleepFromReader": True}
    (card / ".crosspoint" / "state.json").write_text(json.dumps(state))


def main():
    fillers = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    if not BIN.exists():
        raise SystemExit(f"missing {BIN}: build with pio run -e sim")
    card = OUT / "card"
    build_card(card, fillers)
    run = OUT / "run"
    run.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, AURELIUS_SIM_SD=str(card), AURELIUS_SIM_OUT=str(run))
    # The sim's log goes through stdio; unbuffer it so the last lines survive "quit".
    cmd = (["stdbuf", "-o0", "-e0"] if shutil.which("stdbuf") else []) + [str(BIN)]
    proc = subprocess.run(cmd, input=SCRIPT, text=True, cwd=run, env=env, capture_output=True, timeout=300)
    log = proc.stdout + proc.stderr
    (run / "sim.log").write_text(log)
    if proc.returncode != 0:
        raise SystemExit(f"simulator exited {proc.returncode}")
    scans = re.findall(r"next_book_scan where=(\w+) dt_us=(\d+) sd_open=(\d+)", log)
    # Each PERF frame line reports SD opens since the previous one. Opens done by
    # an idle scan in between happened while reading, not on the menu open.
    menu_open_frame = -1
    idle_since_frame = 0
    for line in log.splitlines():
        m = re.search(r"next_book_scan where=idle dt_us=\d+ sd_open=(\d+)", line)
        if m:
            idle_since_frame += int(m.group(1))
            continue
        m = re.search(r"\[PERF\] screen=\S* dt_ms=\d+ .*sd_open=(\d+) sd_write=\d+ sd_meta=\d+", line)
        if m:
            menu_open_frame = int(m.group(1)) - idle_since_frame
            idle_since_frame = 0
    layout = json.loads((run / "menu.png").with_suffix(".layout.json").read_text())
    menu_texts = [e["text"] for e in layout["elements"] if e["kind"] == "text"]
    where = scans[0][0] if scans else "none"
    print(f"menuopen: {fillers} filler books, activity={layout.get('activity')}")
    for w, us, opens in scans:
        print(f"  folder scan: where={w} host_us={us} sd_open={opens}")
    print(f"  menu open (press to menu frame): sd_open={menu_open_frame}")
    print(f"  menu rows: {menu_texts}")
    problems = []
    if layout.get("activity") != "EpubReaderMenu":
        problems.append(f"menu did not open ({layout.get('activity')})")
    if len(scans) != 1:
        problems.append(f"expected one folder scan, saw {len(scans)}")
    if EXPECT_IDLE and where != "idle":
        problems.append(f"folder scan ran on {where}, expected idle")
    if EXPECT_IDLE and menu_open_frame > fillers // 2:
        problems.append(f"menu-open frame still did {menu_open_frame} SD opens")
    if problems:
        print("menuopen: FAIL: " + "; ".join(problems))
        return 1
    print("menuopen: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
