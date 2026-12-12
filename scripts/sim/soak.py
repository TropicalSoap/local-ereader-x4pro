#!/usr/bin/env python3
"""Long scripted soak of the host simulator.

One card, built once from the grid library with a seeded reading goal. Each
session is a sim process: boot, actions, hold power (the real sleep path),
quit. The next session sets AURELIUS_SIM_WAKEUP=power and must resume the reader.

  python3 scripts/sim/soak.py
  python3 scripts/sim/soak.py --quick
  python3 scripts/sim/soak.py --seed 1 --sessions 6
"""

import argparse
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fixtures  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_SOAK_OUT", ROOT / "sim-out" / "soak"))

# Grid Frankenstein is 19 pages. The right after the end repeats that screen.
LONG_LIMIT = 16
# Alice in the same library is 4 pages. Two rights from the start still change text.
SHORT_LIMIT = 2
# mallinfo2().uordblks on the shelf after the reader is gone. One layout frame
# stays allocated. The first two returns still pick up the reader cache and
# the second book's cover (one cold session stepped about 8 KB once, then
# stopped). Later samples on a six-session run stayed within about 1 KB.
# 2048 B/cycle is above that scatter and below a leaked reader section.
HEAP_BUDGET = 2048
NOTICES = ("Today's reading done.", "Goal met.", "Sync the clock to track reading days.")

GOAL = {
    "days": [],
    "goals": [
        {
            "path": "/frankenstein.epub",
            "title": "Frankenstein",
            "due": 20301231,
            "created": 20261001,
            "start": 0,
            "last": 0,
            "pagesLeft": 40,
            "hasPages": True,
            "quotaHit": 0,
            "done": False,
            "leftAtStart": 40,
            "needAtStart": 4,
            "dayStart": 20261001,
            "turnsDone": 0,
        }
    ],
}


def texts_of(layout):
    return tuple(e["text"] for e in layout["elements"] if e["kind"] == "text" and e["text"] not in NOTICES)


def fingerprint(layout):
    parts = []
    for e in layout["elements"]:
        if e["kind"] == "text":
            parts.append(("t", e["text"], e["x"], e["y"]))
        elif e["kind"] in ("fill", "stroke") and e["w"] >= 8 and e["h"] >= 8:
            parts.append((e["kind"], e.get("color"), e["x"], e["y"], e["w"], e["h"]))
    return tuple(parts)


class Script:
    def __init__(self):
        self.lines = []
        self.checks = []
        self.actions = 0
        self.heaps = 0
        self.n = 0
        self.last = None

    def line(self, text):
        self.lines.append(text)

    def shot(self, check):
        name = f"{self.n:04d}"
        self.n += 1
        self.line(f"screenshot {name}.png")
        check = dict(check)
        check["prev"] = self.last
        self.checks.append((name, check))
        self.last = name
        return name

    def act(self, cmd, check):
        self.line(cmd)
        self.line("idle 400")
        self.actions += 1
        check = dict(check)
        check["cmd"] = cmd
        self.shot(check)

    def heap(self):
        self.line("heap")
        self.heaps += 1


def turn_forward(script, pos, count, limit):
    while pos + count > limit and pos > 0:
        script.act("press left", {"activity": "EpubReader", "change": "text"})
        pos -= 1
    for _ in range(count):
        if pos >= limit:
            break
        script.act("press right", {"activity": "EpubReader", "change": "text"})
        pos += 1
    return pos


def toolbar(script):
    page = script.last
    script.act("press confirm", {"activity": "EpubReader", "change": "text"})
    script.act("press back", {"activity": "EpubReader", "same_as": page})


def settings_block(script):
    script.act("tap 360 772", {"activity": "Settings", "contains": ("Display",)})
    script.act("press down", {"activity": "Settings", "change": "any"})
    script.act("press down", {"activity": "Settings", "change": "any"})
    script.act("press confirm", {"activity": "Settings", "change": "text"})
    script.act("press down", {"activity": "Settings", "change": "any"})
    script.act("press down", {"activity": "Settings", "change": "any"})
    script.act("press confirm", {"activity": "Settings", "change": "text"})
    # Closing the popup leaves a Settings row selected; one Back goes Home.
    script.act("press back", {"activity": "Home"})


def build_session(rng, quick, resumed, pos, short_left, action_floor):
    script = Script()
    script.line("idle 400")
    if resumed:
        script.shot({"activity": "EpubReader"})
    else:
        script.shot({"activity": "Home", "contains": ("Library",)})
        script.act("press confirm", {"activity": "EpubReader", "contains": ("Frankenstein",)})

    tour = 32 if quick else 36
    in_reader = True
    while True:
        if not in_reader:
            script.act("press confirm", {"activity": "EpubReader"})
        count = rng.randint(4, 6) if quick else rng.randint(10, 16)
        pos = turn_forward(script, pos, count, LONG_LIMIT)
        toolbar(script)
        script.act("press back", {"activity": "Home"})
        script.heap()
        in_reader = False
        if script.actions >= max(1, action_floor - tour):
            break

    script.act("press down", {"activity": "Home", "change": "any"})
    script.act("press up", {"activity": "Home", "change": "any"})
    script.act("press right", {"activity": "Home", "change": "any"})
    script.act("press confirm", {"activity": "EpubReader"})
    turns = 1 if quick else min(SHORT_LIMIT, short_left)
    for _ in range(turns):
        if short_left <= 0:
            break
        script.act("press right", {"activity": "EpubReader", "change": "text"})
        short_left -= 1
    script.act("press back", {"activity": "Home"})
    script.heap()
    # Recent list is most-recent first, so Right from the shelf opens Frankenstein again.
    script.act("press right", {"activity": "Home", "change": "any"})
    script.act("press confirm", {"activity": "EpubReader"})
    script.act("press back", {"activity": "Home"})
    script.heap()

    settings_block(script)
    script.act("tap 40 28", {"activity": "Home", "contains": ("History",)})
    script.act("press confirm", {"activity": "Home", "contains": ("Device",)})
    # Back walks out the way it came: Device, History, then the shelf.
    script.act("press back", {"activity": "Home", "contains": ("History",)})
    script.act("press back", {"activity": "Home", "contains": ("Library",)})
    script.act("tap 120 772", {"activity": "FileBrowser"})
    # Home comes back where it was: Frankenstein, the book opened last, still selected.
    script.act("press back", {"activity": "Home", "contains": ("Frankenstein",)})
    script.act("press confirm", {"activity": "EpubReader"})
    toolbar(script)
    script.line("hold power 2000")
    script.line("idle 400")
    script.actions += 1
    script.shot({"activity": "Sleep"})
    script.line("quit")
    return script, pos, short_left


def slope_of(values):
    n = len(values)
    if n < 2:
        return 0.0
    mean_x = (n - 1) / 2
    mean_y = sum(values) / n
    var_x = sum((i - mean_x) ** 2 for i in range(n))
    if var_x == 0:
        return 0.0
    cov = sum((i - mean_x) * (y - mean_y) for i, y in enumerate(values))
    return cov / var_x


def check_layouts(workdir, checks):
    failures = []
    layouts = {}
    for name, check in checks:
        path = workdir / f"{name}.layout.json"
        if not path.exists():
            failures.append(f"{check.get('cmd', 'screenshot')} {name}: no frame at {path.with_suffix('.png')}")
            continue
        layout = json.loads(path.read_text())
        layouts[name] = layout
        activity = layout.get("activity")
        want = check.get("activity")
        if want and activity != want:
            failures.append(
                f"{check.get('cmd', name)} -> {name}: activity {activity!r}, wanted {want!r} ({path.with_suffix('.png')})"
            )
        shown = texts_of(layout)
        for needle in check.get("contains", ()):
            if not any(needle.lower() in item.lower() for item in shown):
                failures.append(
                    f"{check.get('cmd', name)} -> {name}: no text contains {needle!r} ({path.with_suffix('.png')})"
                )
        prev_name = check.get("prev")
        prev = layouts.get(prev_name) if prev_name else None
        change = check.get("change")
        if change and prev is None:
            failures.append(f"{check.get('cmd', name)} -> {name}: no previous frame to compare")
        elif change == "text" and texts_of(prev) == shown:
            failures.append(f"{check.get('cmd', name)} -> {name}: text did not change ({path.with_suffix('.png')})")
        elif change == "any" and fingerprint(prev) == fingerprint(layout):
            failures.append(f"{check.get('cmd', name)} -> {name}: screen did not change ({path.with_suffix('.png')})")
        same = check.get("same_as")
        if same and same in layouts and texts_of(layouts[same]) != shown:
            failures.append(
                f"{check.get('cmd', name)} -> {name}: text did not return ({path.with_suffix('.png')})"
            )
    return failures


def run_session(number, sessions, script, card, wakeup):
    workdir = OUT / f"session-{number:02d}"
    shutil.rmtree(workdir, ignore_errors=True)
    workdir.mkdir(parents=True)
    # The sim's clock zone is pinned to UTC and check_card reads the reading log by UTC date, so the
    # result no longer depends on the shell's TZ (a CST evening is already tomorrow in UTC).
    env = dict(os.environ, AURELIUS_SIM_SD=str(card), TZ="UTC")
    if wakeup:
        env["AURELIUS_SIM_WAKEUP"] = "power"
    timeout = 120 + script.actions * 3
    started = time.monotonic()
    try:
        proc = subprocess.run(
            [str(BIN)],
            input="\n".join(script.lines) + "\n",
            cwd=workdir,
            env=env,
            capture_output=True,
            text=True,
            timeout=timeout,
        )
    except subprocess.TimeoutExpired as exc:
        err = exc.stderr or ""
        out = exc.stdout or ""
        if isinstance(err, bytes):
            err = err.decode("utf-8", "replace")
        if isinstance(out, bytes):
            out = out.decode("utf-8", "replace")
        (workdir / "sim.log").write_text(err)
        (workdir / "stdout.log").write_text(out)
        return {
            "failures": [f"session {number}: timed out after {timeout}s"],
            "actions": script.actions,
            "heaps": [],
            "seconds": round(time.monotonic() - started, 1),
        }
    (workdir / "sim.log").write_text(proc.stderr)
    (workdir / "stdout.log").write_text(proc.stdout)
    failures = []
    if proc.returncode != 0:
        failures.append(f"session {number}: sim exited {proc.returncode}")
    if "sim: quit" not in proc.stderr:
        failures.append(f"session {number}: sim did not reach quit")
    if wakeup:
        power = [line for line in proc.stdout.splitlines() if "reason=power" in line]
        if not power:
            failures.append(f"session {number}: wake log has no reason=power")
        elif not any("persisted=1" in line for line in power):
            failures.append(f"session {number}: power wake was not a persisted sleep")
    failures.extend(check_layouts(workdir, script.checks))
    heaps = [int(n) for n in re.findall(r"sim: heap (\d+)", proc.stderr)]
    if len(heaps) != script.heaps:
        failures.append(f"session {number}: heap samples {len(heaps)}, wanted {script.heaps}")
    return {
        "failures": failures,
        "actions": script.actions,
        "heaps": heaps,
        "seconds": round(time.monotonic() - started, 1),
    }


def session_slope(heaps):
    if len(heaps) >= 4:
        warmup = 2
    elif len(heaps) == 3:
        warmup = 1
    else:
        warmup = 0
    sample = heaps[warmup:]
    return slope_of(sample), sample, warmup


def check_card(card, failures, started_utc):
    cross = card / ".crosspoint"
    log_path = cross / "reading_log.json"
    recent_path = cross / "recent.json"
    state_path = cross / "state.json"
    for path in (log_path, recent_path, state_path):
        if not path.exists():
            failures.append(f"missing {path}")
            return
    log = json.loads(log_path.read_text())
    # The run can straddle UTC midnight: count pages on the day it started and on the day it ends.
    today = int(datetime.now(timezone.utc).strftime("%Y%m%d"))
    days = {today, int(started_utc.strftime("%Y%m%d"))}
    pages = 0
    for day in log.get("days", []):
        if day.get("ymd") in days:
            pages += day.get("pages", 0)
    goal = None
    for item in log.get("goals", []):
        if "frankenstein" in item.get("path", ""):
            goal = item
            break
    recent = json.loads(recent_path.read_text())
    books = recent.get("books", [])
    read = [book for book in books if book.get("progress", 0) > 0]
    state = json.loads(state_path.read_text())
    print(
        f"reading log {today}: pages={pages}"
        f" goal path={None if goal is None else goal.get('path')}"
        f" last={None if goal is None else goal.get('last')}"
        f" turns={None if goal is None else goal.get('turnsDone')}"
    )
    for book in read:
        print(f"recent {book.get('path')} progress={book.get('progress')}")
    print(
        f"state lastSleepFromReader={state.get('lastSleepFromReader')}"
        f" open={state.get('openEpubPath')}"
        f" showBootScreen={state.get('showBootScreen')}"
    )
    if pages <= 0:
        failures.append(f"reading log has no pages for {today}")
    if goal is None:
        failures.append("reading log has no Frankenstein goal")
    elif not (goal.get("last", 0) > 0 or goal.get("turnsDone", 0) > 0):
        failures.append(
            f"goal did not move: last={goal.get('last')} turns={goal.get('turnsDone')}"
        )
    frank = [book for book in read if "frankenstein" in book.get("path", "")]
    if not frank:
        failures.append("recent.json has no Frankenstein progress")
    if not state.get("lastSleepFromReader"):
        failures.append("state lastSleepFromReader is false after sleeping in the reader")
    if state.get("showBootScreen") is not False:
        failures.append(f"state showBootScreen={state.get('showBootScreen')}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--sessions", type=int)
    parser.add_argument("--quick", action="store_true")
    args = parser.parse_args()
    if not BIN.exists():
        print(f"soak: missing {BIN}; build it with: pio run -e sim", file=sys.stderr)
        return 2
    sessions = args.sessions if args.sessions else (2 if args.quick else 6)
    action_floor = 30 if args.quick else 72
    rng = random.Random(args.seed)
    if OUT.exists():
        shutil.rmtree(OUT)
    card = OUT / "sd"
    fixtures.build("grid", card)
    cross = card / ".crosspoint"
    cross.mkdir(parents=True, exist_ok=True)
    (cross / "reading_log.json").write_text(json.dumps(GOAL))

    pos = 0
    short_left = SHORT_LIMIT
    results = []
    failures = []
    actions = 0
    started = time.monotonic()
    started_utc = datetime.now(timezone.utc)
    for number in range(1, sessions + 1):
        script, pos, short_left = build_session(
            rng, args.quick, number > 1, pos, short_left, action_floor
        )
        result = run_session(number, sessions, script, card, number > 1)
        results.append(result)
        actions += result["actions"]
        failures.extend(result["failures"])
        print(
            f"session {number}: {result['actions']} actions, {len(result['failures'])} failures,"
            f" {result['seconds']}s, heaps={result['heaps']}"
        )
        for item in result["failures"]:
            print(f"  {item}")

    slopes = []
    maxima = []
    for index, result in enumerate(results, 1):
        slope, sample, warmup = session_slope(result["heaps"])
        if len(sample) >= 2:
            slopes.append(slope)
            maxima.append(max(result["heaps"]))
            print(
                f"session {index} heap: warmup {warmup}, sample {sample},"
                f" slope {slope:.1f} B/cycle, max {max(result['heaps'])}"
            )
            if slope > HEAP_BUDGET:
                failures.append(
                    f"session {index}: heap slope {slope:.1f} B/cycle exceeds {HEAP_BUDGET}"
                )
        elif result["heaps"]:
            failures.append(f"session {index}: not enough heap checkpoints {result['heaps']}")

    check_card(card, failures, started_utc)
    worst = max(slopes) if slopes else 0.0
    peak = max(maxima) if maxima else 0
    elapsed = round(time.monotonic() - started, 1)
    print(
        f"soak: {sessions} sessions, {actions} actions, {len(failures)} failures,"
        f" heap slope {worst:.1f} B/cycle"
    )
    print(f"heap max {peak} B, budget {HEAP_BUDGET} B/cycle, wall {elapsed}s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
