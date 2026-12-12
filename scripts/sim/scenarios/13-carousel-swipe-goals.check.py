#!/usr/bin/env python3
"""13: swipe moves the carousel, the GOALS button opens Goals, notches are gone."""

import json
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))


def texts(path):
    data = json.loads(Path(path).read_text())
    return data.get("activity"), [e.get("text", "") for e in data.get("elements", []) if e.get("kind") == "text"]


def has(texts, *needles):
    blob = " ".join(texts)
    return all(n in blob for n in needles)


def notch_rows(png, y0, y1):
    """Count a 4 px / 16 px ruler in rows y0..y1 (the old tick band)."""
    im = Image.open(png).convert("L")
    w, h = im.size
    short = 0
    for y in range(y0, min(y1 + 1, h)):
        row = [im.getpixel((x, y)) for x in range(w)]
        ink = [i for i, p in enumerate(row) if p < 128]
        # A tick lattice lights x%4==0 much more often than the other columns.
        every4 = sum(1 for x in ink if x % 4 == 0)
        others = len(ink) - every4
        if every4 >= 40 and every4 > others * 2:
            short += 1
    return short


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    home = out / "13-home.png"
    after = out / "13-after-swipe.png"
    fling = out / "13-after-fling.png"
    goals = out / "13-goals.png"
    hold = out / "13-after-hold.png"
    reader = out / "13-reader.png"
    settings = out / "13-settings.png"
    files = out / "13-files.png"
    for p in (home, after, fling, goals, hold, reader, settings, files):
        if not p.exists():
            raise SystemExit(f"13: missing {p.name}")

    act, home_t = texts(out / "13-home.layout.json")
    if act != "Home" or not has(home_t, "GOALS", "BROWSE FILES", "SETTINGS"):
        raise SystemExit(f"13: home missing action-bar labels ({act} {home_t[:12]})")
    if not has(home_t, "FRANKENSTEIN") and not has(home_t, "Frankenstein"):
        raise SystemExit(f"13: expected Frankenstein on the first home frame, got {home_t[:16]}")

    act, swipe_t = texts(out / "13-after-swipe.layout.json")
    if act != "Home":
        raise SystemExit(f"13: after swipe, wanted Home, got {act}")
    if has(swipe_t, "FRANKENSTEIN") or has(swipe_t, "Frankenstein"):
        raise SystemExit("13: a one-book left swipe should have left Frankenstein")
    if not has(swipe_t, "ALICE") and not has(swipe_t, "Alice"):
        raise SystemExit(f"13: a one-book left swipe should show Alice, got {swipe_t[:16]}")

    act, fling_t = texts(out / "13-after-fling.layout.json")
    if act != "Home":
        raise SystemExit(f"13: after fling, wanted Home, got {act}")
    if has(fling_t, "ALICE") or has(fling_t, "Alice"):
        raise SystemExit("13: a long swipe should have moved past Alice")

    act, goals_t = texts(out / "13-goals.layout.json")
    if act != "Habits":
        raise SystemExit(f"13: GOALS button should open Habits, got {act}")
    if not has(goals_t, "GOALS") and not has(goals_t, "Goals"):
        raise SystemExit(f"13: Goals screen missing GOALS label, got {goals_t[:16]}")

    act, settings_t = texts(out / "13-settings.layout.json")
    if act != "Settings":
        raise SystemExit(f"13: right-third tap should still open Settings, got {act}")
    act, files_t = texts(out / "13-files.layout.json")
    if act != "FileBrowser":
        raise SystemExit(f"13: left-third tap should still open FileBrowser, got {act}")

    act, hold_t = texts(out / "13-after-hold.layout.json")
    if act != "Home":
        raise SystemExit(f"13: after hold-to-scroll, wanted Home, got {act}")
    if fling_t == hold_t:
        raise SystemExit("13: holding Right should have moved the carousel")

    if notch_rows(home, 57, 62) > 0:
        raise SystemExit("13: home header still has ruler notches")
    if notch_rows(reader, 57, 62) > 0:
        raise SystemExit("13: reader header still has ruler notches")
    # Reader footer ticks used to sit just below the hairline of the foot band.
    if notch_rows(reader, 744, 762) > 0:
        raise SystemExit("13: reader footer still has ruler notches")

    print("13: ok")


if __name__ == "__main__":
    main()
