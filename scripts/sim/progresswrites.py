#!/usr/bin/env python3
"""A redraw that changes nothing must not rewrite the reading position.

Opens a book whose chapter is long enough to stay partly laid out, turns two pages, then opens and closes
the reader toolbar ten times. Each open or close repaints the page without moving it. The first repaint
may save (the chapter's estimated length can still be settling); after that none may write to the card.
Before the fix the saved length was an estimate but the comparison used the real page count, so the two
never matched and every repaint wrote the position again.

  AURELIUS_SIM_BIN=.pio/build/sim/program python3 scripts/sim/progresswrites.py
"""

import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import fixtures  # noqa: E402

BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_PROGRESSWRITES_OUT", ROOT / "sim-out" / "progresswrites"))
CYCLES = 10
SCRIPT = (
    "wait 2000\npress confirm\nwait 2500\npress right\nwait 800\npress right\nwait 800\n"
    + "press confirm\nwait 900\npress back\nwait 900\n" * CYCLES
    + "press confirm\nwait 900\nquit\n"
)


def main():
    card = OUT / "sd"
    shutil.rmtree(OUT, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    fixtures.epub(card / "huge.epub", "The Big Road", "Mara Quill", titles=["One", "Two"], paragraphs=300)
    (card / ".crosspoint" / "settings.json").write_text(
        json.dumps({"uiTheme": 6, "aureliusStyle": 0, "aureliusThemeMigrated": 1})
    )
    env = dict(os.environ, AURELIUS_SIM_SD=str(card), AURELIUS_SIM_OUT=str(OUT))
    proc = subprocess.run([str(BIN)], input=SCRIPT, text=True, cwd=OUT, env=env, capture_output=True, timeout=300)
    log = proc.stdout + proc.stderr
    (OUT / "sim.log").write_text(log)

    frames = [int(m.group(1)) for m in re.finditer(r"\[PERF\] screen=reader .*? sd_write=(\d+)", log)]
    # frames[0] is the open, frames[1:3] the two page turns; the rest are repaints that move nothing.
    repaints = frames[3:]
    if len(repaints) < CYCLES:
        raise SystemExit(f"expected at least {CYCLES} repaints, saw {len(repaints)}: {frames}")
    writes = sum(repaints)
    print(f"progresswrites: {len(repaints)} repaints, {writes} writes")
    if writes > 1:
        raise SystemExit(f"repaints without a page change wrote the position {writes} times: {repaints}")
    print("progresswrites: ok")


if __name__ == "__main__":
    main()
