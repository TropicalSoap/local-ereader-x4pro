#!/usr/bin/env python3
"""Coverage sweep for the UI: every reachable screen, every reader orientation
and font size, and the library edge cases.

Each case runs on a fresh card. Every captured frame must pass
scripts/sim/layoutcheck.py and the expectations listed with it: the activity on
screen, text that must be visible, and whether a selection must be visible.

  python3 scripts/sim/sweep.py                  # every case
  python3 scripts/sim/sweep.py reader- home-    # cases whose name starts with a prefix
  python3 scripts/sim/sweep.py --explore grid "tap 360 772" "press down"
                                                # print what each step shows
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fixtures  # noqa: E402
from layoutcheck import CHROME_ROWS, Frame  # noqa: E402
from sweep_cases import CASES  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_SWEEP_OUT", ROOT / "sim-out" / "sweep"))


def texts(layout):
    return [e for e in layout["elements"] if e["kind"] == "text"]


def box(e):
    return (e["x"], e["y"], e["x"] + e["w"], e["y"] + e["h"])


def inside(inner, outer):
    return inner[0] >= outer[0] and inner[1] >= outer[1] and inner[2] <= outer[2] and inner[3] <= outer[3]


def has_selection(layout):
    """A dark fill with text or an icon on it, a frame of 2px or more around content, or an outlined icon."""
    elements = layout["elements"]
    content = [e for e in elements if e["kind"] in ("text", "image") and e["w"] > 0]
    for f in elements:
        if f["kind"] == "fill" and f["color"] in ("black", "gray") and f["w"] > 8 and f["h"] > 8:
            if any(c["seq"] > f["seq"] and inside(box(c), box(f)) for c in content):
                return True
        if f["kind"] == "stroke":
            enclosed = [c for c in content if inside(box(c), box(f))]
            if (f["lw"] >= 2 and enclosed) or any(c["kind"] == "image" for c in enclosed):
                return True
    return False


def check_frame(path, expect):
    layout = json.loads(path.read_text())
    problems = Frame(path).check()
    want = expect.get("activity")
    if want and layout["activity"] != want:
        problems.append(f"expect: activity {layout['activity']!r}, wanted {want!r}")
    shown = [t["text"] for t in texts(layout)]
    for needle in expect.get("text", ()):
        if not any(needle.lower() in s.lower() for s in shown):
            problems.append(f"expect: visible text should contain {needle!r}")
    for needle in expect.get("absent", ()):
        if any(needle.lower() in s.lower() for s in shown):
            problems.append(f"expect: {needle!r} should not be on screen")
    if expect.get("selection") and not has_selection(layout):
        problems.append("expect: no visible selection")
    size = expect.get("size")
    if size and (layout["width"], layout["height"]) != size:
        problems.append(f"expect: frame {layout['width']}x{layout['height']}, wanted {size[0]}x{size[1]}")
    frames = [e for e in layout["elements"] if e["kind"] == "stroke" and e["color"] == "black" and e["lw"] >= 4]
    framed = expect.get("framed")
    if framed is not None and len(frames) != framed:
        problems.append(f"expect: {len(frames)} selection frames, wanted {framed}")
    at = expect.get("framed_at")
    if at is not None and at in ((12, 64), (12, 293), (12, 522)) and any("AURELIUS" in s for s in shown):
        at = (at[0], at[1] + 32)
    if at is not None and (len(frames) != 1 or abs(frames[0]["x"] - at[0]) > 2 or abs(frames[0]["y"] - at[1]) > 2):
        where = [(f["x"], f["y"]) for f in frames]
        problems.append(f"expect: one selection frame at {at}, found {where}")
    if expect.get("bare_foot"):
        top = layout["height"] - CHROME_ROWS
        drawn = [e for e in layout["elements"] if e["kind"] != "image" and not e.get("overlay")]
        drawn = [e for e in drawn if e["y"] + e["h"] > top]
        if drawn:
            problems.append(f"expect: only the page's own footer, but the reader drew {len(drawn)} element(s) there")
    earlier = expect.get("same_as")
    if earlier:
        before = json.loads((path.parent / f"{earlier}.layout.json").read_text())
        placed = sorted((t["text"], t["x"], t["y"]) for t in texts(layout))
        if sorted((t["text"], t["x"], t["y"]) for t in texts(before)) != placed:
            problems.append(f"expect: visible text differs from {earlier}")
    return problems


def script_for(case):
    lines = []
    for step in case.steps:
        if isinstance(step, tuple):
            lines.append(f"screenshot {step[1]}.png")
        else:
            lines.append(step)
    lines.append("quit")
    return "\n".join(lines) + "\n"


def run_case(case):
    workdir = OUT / case.name
    shutil.rmtree(workdir, ignore_errors=True)
    sd = workdir / "sd"
    fixtures.build(case.library, sd)
    if case.settings:
        (sd / ".crosspoint").mkdir(parents=True, exist_ok=True)
        (sd / ".crosspoint" / "settings.json").write_text(json.dumps(case.settings))
    for rel, content in case.files.items():
        target = sd / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content)
    env = dict(os.environ, AURELIUS_SIM_SD=str(sd), **case.env)
    started = time.monotonic()
    proc = subprocess.run(
        [str(BIN)], input=script_for(case), cwd=workdir, env=env, capture_output=True, text=True, timeout=600
    )
    (workdir / "sim.log").write_text(proc.stderr)
    result = {"case": case.name, "seconds": round(time.monotonic() - started, 1), "frames": [], "errors": []}
    if proc.returncode != 0:
        result["errors"].append(f"sim exited {proc.returncode}")
    if "sim: quit" not in proc.stderr:
        result["errors"].append("sim did not reach quit")
    if "sim: idle timed out" in proc.stderr:
        result["errors"].append("the UI never went quiet: an idle ran out after 30 s of frames")
    for step in case.steps:
        if not isinstance(step, tuple):
            continue
        _, name, expect = step
        path = workdir / f"{name}.layout.json"
        if not path.exists():
            result["frames"].append({"frame": name, "problems": ["no frame captured"]})
            continue
        result["frames"].append({"frame": name, "problems": check_frame(path, expect)})
    return result


def explore(library, commands, settings):
    workdir = OUT / "explore"
    shutil.rmtree(workdir, ignore_errors=True)
    sd = workdir / "sd"
    fixtures.build(library, sd)
    if settings:
        (sd / ".crosspoint").mkdir(parents=True, exist_ok=True)
        (sd / ".crosspoint" / "settings.json").write_text(settings)
    lines = ["idle 600", "screenshot 00.png"]
    for i, cmd in enumerate(commands, 1):
        lines += [cmd, "idle 500", f"screenshot {i:02d}.png"]
    lines.append("quit")
    env = dict(os.environ, AURELIUS_SIM_SD=str(sd))
    proc = subprocess.run(
        [str(BIN)], input="\n".join(lines) + "\n", cwd=workdir, env=env, capture_output=True, text=True, timeout=300
    )
    (workdir / "sim.log").write_text(proc.stderr)
    for i in range(len(commands) + 1):
        path = workdir / f"{i:02d}.layout.json"
        label = "start" if i == 0 else commands[i - 1]
        if not path.exists():
            print(f"{i:02d} {label}: no frame")
            continue
        layout = json.loads(path.read_text())
        shown = [t["text"] for t in texts(layout)]
        problems = Frame(path).check()
        print(f"{i:02d} {label} -> {layout['activity']} sel={has_selection(layout)} problems={len(problems)}")
        print("    " + " | ".join(shown[:24]))
    print(f"frames in {workdir}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("prefixes", nargs="*")
    parser.add_argument("--explore", metavar="LIBRARY")
    parser.add_argument("--settings", default="")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    args = parser.parse_args()
    if not BIN.exists():
        print(f"sweep: missing {BIN}; build it with: pio run -e sim", file=sys.stderr)
        return 2
    if args.explore:
        explore(args.explore, args.prefixes, args.settings)
        return 0
    cases = [c for c in CASES if not args.prefixes or any(c.name.startswith(p) for p in args.prefixes)]
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(run_case, cases))
    frames = failed = 0
    for r in results:
        bad = [f for f in r["frames"] if f["problems"]]
        frames += len(r["frames"])
        failed += len(bad)
        status = "ok" if not bad and not r["errors"] else "FAIL"
        print(f"{status:4} {r['case']} ({len(r['frames'])} frames, {r['seconds']}s)")
        for err in r["errors"]:
            print(f"     {err}")
        for f in bad:
            print(f"     {f['frame']}:")
            for p in f["problems"]:
                print(f"       {p}")
    (OUT / "summary.json").write_text(json.dumps(results, indent=1))
    errors = sum(len(r["errors"]) for r in results)
    print(f"sweep: {len(cases)} cases, {frames - failed}/{frames} frames clean, {errors} run errors")
    return 1 if failed or errors else 0


if __name__ == "__main__":
    sys.exit(main())
