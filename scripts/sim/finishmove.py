#!/usr/bin/env python3
"""Finishing a book with "Move finished books to /Read" on.

Reads the sample to its end-of-book stamp, leaves it, and checks the card:

  - the book now lives in /read and its old path is gone
  - its cache folder moved to the new path's hash (so it keeps its saved
    position, layout cache and cover) and the old cache folder is gone
  - recent.json names the new path, with the cover inside the moved cache
  - state.json's open-book path follows the move

When strace is installed it also counts the recents saves made by the move
itself (after the book rename): exactly one.

  AURELIUS_SIM_BIN=.pio/build/sim/program python3 scripts/sim/finishmove.py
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
OUT = Path(os.environ.get("AURELIUS_FINISHMOVE_OUT", ROOT / "sim-out" / "finishmove"))
SAMPLE = ROOT / "test" / "fixtures" / "books" / "pride-and-prejudice-sample.epub"
FINISH = (ROOT / "scripts" / "sim" / "scenarios" / "15-finish-book.txt").read_text()
STYLE = int(os.environ.get("AURELIUS_STYLE", "0"))


def fresh_card(card):
    shutil.rmtree(card, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    shutil.copy(SAMPLE, card / SAMPLE.name)
    settings = {"uiTheme": 6, "aureliusStyle": STYLE, "aureliusThemeMigrated": 1, "moveFinishedToReadFolder": 1}
    (card / ".crosspoint" / "settings.json").write_text(json.dumps(settings))


def run(card, out, script, trace=None):
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, AURELIUS_SIM_SD=str(card), AURELIUS_SIM_OUT=str(out))
    cmd = [str(BIN)]
    if trace:
        cmd = ["strace", "-f", "-qq", "-e", "trace=openat,rename,renameat,renameat2", "-o", str(trace)] + cmd
    proc = subprocess.run(cmd, input=script, text=True, cwd=out, env=env, capture_output=True, timeout=180)
    (out / "sim.log").write_text(proc.stdout + proc.stderr)
    if proc.returncode != 0:
        raise SystemExit(f"{out}: simulator exited {proc.returncode}")


def cache_dirs(card):
    return sorted(p.name for p in (card / ".crosspoint").glob("epub_*") if p.is_dir())


def recents_saves_after_move(trace):
    lines = trace.read_text().splitlines()
    moved = [i for i, l in enumerate(lines) if re.search(r'rename\(".*\.epub", ".*/read/', l)]
    if not moved:
        return None
    return sum(1 for l in lines[moved[-1] :] if "recent.json.tmp" in l and "O_WRONLY" in l)


def main():
    if not BIN.exists():
        raise SystemExit(f"missing {BIN}: build with pio run -e sim")
    card = OUT / "card"
    fresh_card(card)
    trace = OUT / "strace.txt" if shutil.which("strace") else None
    run(card, OUT / "1-finish", FINISH, trace)
    problems = []
    moved = card / "read" / SAMPLE.name
    if not moved.exists():
        problems.append("book is not in /read")
    if (card / SAMPLE.name).exists() or (card / "Books" / SAMPLE.name).exists():
        problems.append("book is still at its old path")
    caches = cache_dirs(card)
    if len(caches) != 1:
        problems.append(f"expected one cache folder, found {caches}")
    recents = json.loads((card / ".crosspoint" / "recent.json").read_text())["books"]
    entry = next((b for b in recents if b["path"] == "/read/" + SAMPLE.name), None)
    if not entry:
        problems.append(f"recent.json does not name the new path: {[b['path'] for b in recents]}")
    elif caches and not entry.get("coverBmpPath", "").startswith(f"/.crosspoint/{caches[0]}/"):
        problems.append(f"recents cover {entry.get('coverBmpPath')!r} is not inside the moved cache {caches[0]}")
    if caches and not list((card / ".crosspoint" / caches[0]).glob("progress.[ab]")):
        problems.append("moved cache holds no saved position")
    state = json.loads((card / ".crosspoint" / "state.json").read_text())
    if state.get("openEpubPath") != "/read/" + SAMPLE.name:
        problems.append(f"state.json openEpubPath is {state.get('openEpubPath')!r}")
    saves = recents_saves_after_move(trace) if trace else None
    if trace and saves != 1:
        problems.append(f"the move saved recent.json {saves} times, expected 1")
    if problems:
        print("finishmove: FAIL: " + "; ".join(problems))
        return 1
    note = f", recents saved {saves}x by the move" if saves is not None else " (strace missing: save count skipped)"
    print(f"finishmove: ok{note}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
