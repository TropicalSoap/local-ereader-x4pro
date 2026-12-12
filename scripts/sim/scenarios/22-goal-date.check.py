#!/usr/bin/env python3
"""Goal by date: every button reaches its screen, and each page shows one battery level."""

import json
import sys
from pathlib import Path


def frame(out: Path, name: str):
    return json.loads((out / f"{name}.layout.json").read_text())


def texts(data) -> list[str]:
    return [e.get("text", "") for e in data["elements"] if e.get("text")]


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    expect = {
        "gd-goals": "Habits",
        "gd-pick": "PickGoalBook",
        "gd-date": "GoalDate",
        "gd-down": "GoalDate",
        "gd-up": "GoalDate",
        "gd-right": "GoalDate",
        "gd-left": "GoalDate",
        "gd-cancel": "Habits",  # Back cancels and returns to Goals
        "gd-date2": "GoalDate",
        "gd-ok": "Habits",  # OK saves the goal and returns to Goals
    }
    for name, activity in expect.items():
        data = frame(out, name)
        if data.get("activity") != activity:
            raise SystemExit(f"{name}: expected {activity}, got {data.get('activity')}")
        shown = texts(data)
        if any("BAT " in t for t in shown):
            raise SystemExit(f"{name}: the status strip repeats the battery: {shown[:6]}")
        if len(data.get("batteries", [])) > 1:
            raise SystemExit(f"{name}: more than one battery icon: {data['batteries']}")

    date = texts(frame(out, "gd-date"))
    for needle in ("Year", "Month", "Day", "Cancel", "OK"):
        if needle not in date:
            raise SystemExit(f"gd-date: missing {needle!r}: {date}")
    if "AURELIUS // FINISH DATE" not in date:
        raise SystemExit(f"gd-date: header should name this screen, not Library: {date}")
    if "// PICK A FINISH DATE" not in date:
        raise SystemExit(f"gd-date: the strip should name the screen: {date}")
    pick = texts(frame(out, "gd-pick"))
    if "AURELIUS // PICK A BOOK" not in pick:
        raise SystemExit(f"gd-pick: header should name this screen, not Settings: {pick}")
    if "AURELIUS // SETTINGS" in pick:
        raise SystemExit(f"gd-pick: still showing the Settings header: {pick}")
    goals = texts(frame(out, "gd-goals"))
    if "AURELIUS // GOALS" not in goals:
        raise SystemExit(f"gd-goals: header should stay GOALS: {goals}")
    # The header's battery is the only one: a percent label and one icon.
    labels = [t for t in date if t.endswith("%") and t[:-1].isdigit()]
    if len(labels) != 1 or len(frame(out, "gd-date")["batteries"]) != 1:
        raise SystemExit(f"gd-date: expected one battery readout, got labels={labels}")

    if not any("1 GOAL" in t for t in texts(frame(out, "gd-ok"))):
        raise SystemExit(f"gd-ok: OK should leave one goal on the Goals screen: {texts(frame(out, 'gd-ok'))}")
    if any("GOAL" in t and t != "AURELIUS // GOALS" and t[0].isdigit() for t in texts(frame(out, "gd-cancel"))):
        raise SystemExit("gd-cancel: Cancel must not save a goal")

    print("goal-date: ok")


if __name__ == "__main__":
    main()
