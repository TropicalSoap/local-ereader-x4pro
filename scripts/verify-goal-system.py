#!/usr/bin/env python3
"""Rerun this to prove goal-system wiring. Exit 0 only if every check passes."""

from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
HAL = ROOT / "lib" / "hal"


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def files_under(*dirs: Path, suffixes: tuple[str, ...] = (".cpp", ".h")) -> list[Path]:
    out: list[Path] = []
    for d in dirs:
        for p in d.rglob("*"):
            if p.is_file() and p.suffix in suffixes:
                out.append(p)
    return out


def search(paths: list[Path], pattern: str) -> list[str]:
    rx = re.compile(pattern)
    hits: list[str] = []
    for p in paths:
        text = read(p)
        if rx.search(text):
            hits.append(str(p.relative_to(ROOT)).replace("\\", "/"))
    return hits


def must_exist(path: Path, pattern: str, label: str) -> str | None:
    if not re.search(pattern, read(path)):
        return f"FAIL {label}: {path.relative_to(ROOT)} missing /{pattern}/"
    return None


def run_host_test(rel_dir: str, name: str) -> str | None:
    exe_candidates = [
        ROOT / "build" / "test" / rel_dir / f"{name}.exe",
        ROOT / "build" / "test" / rel_dir / name,
        ROOT / "test" / "build" / rel_dir / name,
    ]
    exe = next((p for p in exe_candidates if p.exists()), None)
    if exe is None:
        return f"FAIL {name} binary not built"
    env = os.environ.copy()
    mingw_bin = os.environ.get("MINGW_BIN")
    if mingw_bin and Path(mingw_bin).exists():
        env["PATH"] = mingw_bin + os.pathsep + env.get("PATH", "")
    run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
    if run.returncode != 0:
        return f"FAIL {name} exit {run.returncode}\n{(run.stdout + run.stderr)[-2000:]}"
    if "PASSED" not in run.stdout:
        return f"FAIL {name} output missing PASSED"
    return None


def main() -> int:
    failures: list[str] = []
    src_files = files_under(SRC, HAL)

    forbidden = {
        "CHAPTER_TITLE": r"\bCHAPTER_TITLE\b",
        "pagesToday": r"\bpagesToday\b",
        "pagesTodayYmd": r"\bpagesTodayYmd\b",
        "pagesPerDayNeeded": r"\bpagesPerDayNeeded\b",
    }
    for name, rx in forbidden.items():
        hits = search(src_files, rx)
        if hits:
            failures.append(f"FAIL leftover {name} in {', '.join(hits)}")

    goal_date = SRC / "activities" / "home" / "GoalDateActivity.cpp"
    for label, rx in (
        ("keypadCell", r"\bkeypadCell\b"),
        ("ACTION_DIGIT", r"\bACTION_DIGIT\b"),
        ("onDigit", r"\bGoalDateActivity::onDigit\b"),
        ("no +/- ACTION_STEP", None),
    ):
        if label == "no +/- ACTION_STEP":
            text = read(goal_date)
            if re.search(r"\bACTION_STEP\b", text):
                failures.append("FAIL GoalDateActivity still has ACTION_STEP (+/-)")
            if re.search(r"\bonNext\s*\(", text) or re.search(r"\bNavNext\b", text):
                failures.append("FAIL GoalDateActivity steps via NavNext (Left/Right also switch fields)")
            if not re.search(r"Button::Up", text) or not re.search(r"Button::Down", text):
                failures.append("FAIL GoalDateActivity does not step on Up/Down only")
            continue
        err = must_exist(goal_date, rx, label)
        if err:
            failures.append(err)

    draw_hits = search(src_files, r"drawStatusBar\s*\(")
    chrome_draw = [h for h in draw_hits]
    if not chrome_draw:
        failures.append("FAIL no drawStatusBar callers")
    theme_h = read(SRC / "components" / "themes" / "BaseTheme.h")
    if "const ReaderChrome& chrome" not in theme_h:
        failures.append("FAIL BaseTheme::drawStatusBar is not ReaderChrome")
    if re.search(r"drawStatusBar\([^)]*std::string title", theme_h):
        failures.append("FAIL old 9-arg drawStatusBar still declared")

    required_make = [
        SRC / "activities" / "reader" / "EpubReaderActivity.cpp",
        SRC / "activities" / "reader" / "TxtReaderActivity.cpp",
        SRC / "activities" / "reader" / "XtcReaderActivity.cpp",
        SRC / "activities" / "settings" / "StatusBarSettingsActivity.cpp",
    ]
    for p in required_make:
        err = must_exist(p, r"ReaderChrome::make", f"ReaderChrome::make in {p.name}")
        if err:
            failures.append(err)

    for p in (
        SRC / "activities" / "reader" / "EpubReaderActivity.cpp",
        SRC / "activities" / "reader" / "TxtReaderActivity.cpp",
        SRC / "activities" / "reader" / "XtcReaderActivity.cpp",
    ):
        err = must_exist(p, r"\bnoteBookPageTurn\b", f"page-turn log in {p.name}")
        if err:
            failures.append(err)
        err = must_exist(p, r"\bsyncProgress\b", f"syncProgress in {p.name}")
        if err:
            failures.append(err)

    settings_h = read(SRC / "CrossPointSettings.h")
    if "BOOK_TITLE = 0, HIDE_TITLE = 1, STATUS_BAR_TITLE_COUNT" not in settings_h.replace("\n", " "):
        if not re.search(
            r"enum STATUS_BAR_TITLE\s*\{\s*BOOK_TITLE\s*=\s*0\s*,\s*HIDE_TITLE\s*=\s*1\s*,\s*STATUS_BAR_TITLE_COUNT\s*\}",
            settings_h,
        ):
            failures.append("FAIL STATUS_BAR_TITLE is not Book=0 Hide=1")
    if "statusBarTitle = HIDE_TITLE" not in settings_h:
        failures.append("FAIL default statusBarTitle is not HIDE_TITLE")
    if "STR_CHAPTER" in read(SRC / "SettingsList.h") and re.search(
        r"statusBarTitle[\s\S]{0,80}STR_CHAPTER", read(SRC / "SettingsList.h")
    ):
        failures.append("FAIL SettingsList still offers Chapter as a title mode")

    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"GoalDateActivity", "Habits launches GoalDate")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"existing->dueYmd", "Habits opens current due")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"drawMonthGrid", "Habits heatmap")
    if err:
        failures.append(err)
    err = must_exist(SRC / "GoalRoster.h", r"kMaxVisible = 10", "ten visible roster rows")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"GoalRoster::measure", "Habits measure")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"GoalRoster::paint", "Habits paint")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "home" / "HabitsActivity.cpp", r"PickGoalBookActivity", "Habits launches picker")
    if err:
        failures.append(err)
    habits_cpp = read(SRC / "activities" / "home" / "HabitsActivity.cpp")
    if re.search(r"getBooks\(\)\s*\[\s*0\s*\]", habits_cpp):
        failures.append("FAIL Habits still binds recents[0]")
    err = must_exist(SRC / "GoalBookPick.h", r"inline int collect", "GoalBookPick::collect")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "ActivityResult.h", r"struct BookPickResult", "BookPickResult")
    if err:
        failures.append(err)
    err = must_exist(SRC / "GoalCopy.cpp", r"STR_GOAL_PAGES_LEFT", "GoalCopy pace uses PAGES_LEFT")
    if err:
        failures.append(err)
    err = must_exist(SRC / "ReadingLog.cpp", r"\bpaceOf\b", "DailyPace via paceOf")
    if err:
        failures.append(err)
    err = must_exist(HAL / "ReadingCalendar.h", r"pagesPerDay", "pagesPerDay catch-up")
    if err:
        failures.append(err)
    calendar_test = ROOT / "test" / "reading_calendar" / "ReadingCalendarTest.cpp"
    err = must_exist(calendar_test, r"MissedDaysRaiseDailyNeed", "missed-day catch-up test")
    if err:
        failures.append(err)
    err = must_exist(SRC / "ReadingLog.h", r"turnsDone", "goal stores turnsDone")
    if err:
        failures.append(err)
    err = must_exist(HAL / "ReadingCalendar.h", r"applyTurn", "applyTurn plus-forward minus-back")
    if err:
        failures.append(err)
    err = must_exist(SRC / "ReadingLog.cpp", r"applyTurn", "page turns use applyTurn")
    if err:
        failures.append(err)
    err = must_exist(calendar_test, r"ApplyTurnPlusForwardMinusBack", "plus-forward minus-back test")
    if err:
        failures.append(err)
    err = must_exist(SRC / "ReadingLog.h", r"kMaxGoals = 10", "goal store holds 10")
    if err:
        failures.append(err)
    err = must_exist(SRC / "GoalBookPick.h", r"kMaxStoredGoals = 10", "picker cap is 10")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "reader" / "EpubReaderActivity.cpp", r"takeNotice", "EPUB quota notice")
    if err:
        failures.append(err)
    err = must_exist(SRC / "activities" / "reader" / "EpubReaderActivity.cpp", r"openSetGoalDays", "reader Set goal")
    if err:
        failures.append(err)

    reader_h = read(SRC / "activities" / "reader" / "EpubReaderActivity.cpp")
    if re.search(r"titleMode\s*==\s*CrossPointSettings::STATUS_BAR_TITLE::CHAPTER", reader_h):
        failures.append("FAIL EPUB still branches on chapter title mode")
    if "getTocItem" in reader_h and "renderStatusBar" in reader_h:
        status_fn = reader_h.split("EpubReaderActivity::renderStatusBar", 1)
        if len(status_fn) > 1 and "getTocItem" in status_fn[1].split("// ---------------------------------------------------------------------------", 1)[0]:
            failures.append("FAIL EPUB renderStatusBar still loads TOC title")

    height_hits = search(src_files, r"getStatusBarHeight\s*\(")
    reader_height = [h for h in height_hits if "/reader/" in h.replace("\\", "/")]
    if reader_height:
        failures.append(f"FAIL readers still call getStatusBarHeight: {', '.join(reader_height)}")

    for rel_dir, name in (
        ("reading_calendar", "ReadingCalendarTest"),
        ("goal_book_pick", "GoalBookPickTest"),
        ("goal_roster", "GoalRosterMeasureTest"),
    ):
        err = run_host_test(rel_dir, name)
        if err:
            failures.append(err)

    if failures:
        print("\n".join(failures))
        print(f"\n{len(failures)} check(s) failed")
        return 1
    print("PASS goal-system wiring")
    print("PASS no leftover CHAPTER_TITLE/pagesToday/pagesPerDayNeeded")
    print("PASS GoalDate keypad, Habits due-date, Home/Habits heatmap")
    print("PASS ReaderChrome on EPUB/TXT/XTC/settings")
    print("PASS roster-first Habits, book picker, GoalBookPick/GoalRoster host tests")
    print("PASS ReadingCalendarTest")
    return 0


if __name__ == "__main__":
    sys.exit(main())
