#!/usr/bin/env python3
"""Compare sim loop CPU of two binaries.

Claim under test: with AURELIUS_SIM_LAYOUT=0, the sim-only hooks in B add no
measurable process CPU against A on the home and reader workloads.

  python3 scripts/sim/bench.py --a <binA> --b <binB> --runs 5 --workload home|reader|all

CPU is the child user+sys time from os.wait4. Fixed waits are wall time only.
A separate callgrind run names the limiter and is not included in the medians.
"""

import argparse
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import threading
import time
from itertools import combinations
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fixtures  # noqa: E402
from pnggray import count_ink, load_gray  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "sim-out" / "bench"

# wait blocks the UI thread. The render task keeps running, so each pause has
# to outlast that step's render or the next press arrives while the render
# lock is still held and the reader drops the turn.
BOOT_MS = 4000
MOVE_MS = 600
SETTINGS_MS = 1500
BACK_MS = 900
OPEN_MS = 8000
PAGE_MS = 1500
TOOL_MS = 900

FRAME_RE = re.compile(r"Time = (\d+) ms from clearScreen to displayBuffer")

# Dark pixels in y 760-798. The reader draws a full-width bar there. The shelf
# action row is text. Settings leaves the band empty. An open toolbar covers the bar.
READER_FOOT_MIN = 4000
SHELF_FOOT = (400, 3500)


def loadavg():
    return Path("/proc/loadavg").read_text().split()[:3]


def median(values):
    if not values:
        return None
    return statistics.median(values)


def build_card(workload, sd):
    """Home uses the grid library. Reader uses one generated book.

    The grid epubs are a single short chapter. Frankenstein, the newest, paginates
    to about 18 pages, and another `press right` opens the next book. A generated
    chapter of 80 paragraphs stays past 60 page turns, so the reader loop is page
    turns and the toolbar rather than next-book loads.
    """
    if workload == "home":
        fixtures.build("grid", sd)
        return
    sd.mkdir(parents=True, exist_ok=True)
    fixtures.epub(sd / "long-chapter.epub", "A Long Chapter", "Bench Author", chapters=1, paragraphs=80)


def script_for(workload, profile=False):
    """Fixed command script. profile=True is the shortened callgrind run."""
    if workload == "home":
        moves = 8 if profile else 40
        toggles = 2 if profile else 10
        move_ms = 2500 if profile else MOVE_MS
        settings_ms = 4000 if profile else SETTINGS_MS
        back_ms = 2500 if profile else BACK_MS
        boot_ms = 8000 if profile else BOOT_MS
        lines = [f"wait {boot_ms}", "screenshot boot.png"]
        cycle = ("right", "down", "left", "up")
        for i in range(moves):
            lines.append(f"press {cycle[i % 4]}")
            lines.append(f"wait {move_ms}")
        for _ in range(toggles):
            lines += [
                "tap 360 772",
                f"wait {settings_ms}",
                "press back",
                f"wait {back_ms}",
                "press back",
                f"wait {back_ms}",
            ]
        lines += ["screenshot end.png", "quit"]
        return "\n".join(lines) + "\n"
    if workload == "reader":
        pages = 8 if profile else 60
        toggles = 2 if profile else 10
        page_ms = 8000 if profile else PAGE_MS
        tool_ms = 3000 if profile else TOOL_MS
        open_ms = 20000 if profile else OPEN_MS
        boot_ms = 8000 if profile else BOOT_MS
        lines = [f"wait {boot_ms}", "screenshot boot.png", "press confirm", f"wait {open_ms}", "screenshot opened.png"]
        for _ in range(pages):
            lines += ["press right", f"wait {page_ms}"]
        for _ in range(toggles):
            lines += ["press confirm", f"wait {tool_ms}", "press back", f"wait {tool_ms}"]
        lines += ["screenshot end.png", "quit"]
        return "\n".join(lines) + "\n"
    raise ValueError(workload)


def expected_screens(workload):
    if workload == "home":
        return {"boot": "shelf", "end": "shelf"}
    return {"boot": "shelf", "opened": "reader", "end": "reader"}


def min_frames(workload):
    # Below a finished run, above a run that never left the shelf or never turned pages.
    return 50 if workload == "home" else 70


def timeout_s(workload, profile=False):
    if profile:
        return 900
    return 240 if workload == "home" else 420


def screen_kind(path):
    """Classify a logical portrait screenshot. Layout json wins when it exists."""
    layout_path = path.with_name(path.stem + ".layout.json")
    activity = None
    if layout_path.exists():
        try:
            activity = json.loads(layout_path.read_text()).get("activity")
        except json.JSONDecodeError:
            activity = None
    try:
        width, height, rows = load_gray(path)
    except SystemExit as exc:
        return "unreadable", {"error": str(exc), "activity": activity}
    if (width, height) != (480, 800):
        return "other", {"size": [width, height], "activity": activity}
    foot = count_ink(rows, 0, 760, width, 798)
    cover_area = width * 210
    covers = count_ink(rows, 0, 70, width, 280) / cover_area
    body_area = (width - 80) * 480
    body = count_ink(rows, 40, 160, width - 40, 640) / body_area
    if foot >= READER_FOOT_MIN:
        kind = "reader"
    elif SHELF_FOOT[0] <= foot <= SHELF_FOOT[1]:
        kind = "shelf"
    elif foot < 200 and body < 0.08:
        kind = "settings"
    elif foot < 400 and body >= 0.08:
        kind = "toolbar"
    else:
        kind = "other"
    info = {"foot": foot, "covers": round(covers, 3), "body": round(body, 3), "activity": activity}
    if activity == "Home":
        kind = "shelf"
    elif activity == "Settings":
        kind = "settings"
    elif activity == "EpubReader" and kind == "toolbar":
        kind = "toolbar"
    elif activity == "EpubReader":
        kind = "reader"
    elif activity == "EpubReaderMenu":
        kind = "menu"
    return kind, info


def run_process(argv, script, cwd, env, timeout):
    """Run argv, feed script to stdin, return exit, cpu seconds, stdout, stderr."""
    proc = subprocess.Popen(
        argv,
        cwd=str(cwd),
        env=env,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    out_box, err_box = [], []

    def drain(stream, box):
        box.append(stream.read())

    threads = [
        threading.Thread(target=drain, args=(proc.stdout, out_box)),
        threading.Thread(target=drain, args=(proc.stderr, err_box)),
    ]
    for thread in threads:
        thread.start()
    proc.stdin.write(script.encode())
    proc.stdin.close()
    deadline = time.monotonic() + timeout
    status = None
    usage = None
    while True:
        pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
        if pid:
            break
        if time.monotonic() > deadline:
            proc.kill()
            pid, status, usage = os.wait4(proc.pid, 0)
            break
        time.sleep(0.05)
    for thread in threads:
        thread.join()
    code = os.waitstatus_to_exitcode(status)
    proc.returncode = code
    cpu = usage.ru_utime + usage.ru_stime
    stdout = out_box[0] if out_box else b""
    stderr = err_box[0] if err_box else b""
    return code, cpu, stdout, stderr


def execute(binary, workload, work, profile=False):
    shutil.rmtree(work, ignore_errors=True)
    sd = work / "sd"
    build_card(workload, sd)
    env = dict(os.environ)
    env["AURELIUS_SIM_SD"] = str(sd)
    env["AURELIUS_SIM_LAYOUT"] = "0"
    argv = ["stdbuf", "-o0", "-e0", str(binary)]
    if profile:
        out_file = work / "callgrind.out"
        argv = [
            "valgrind",
            "--tool=callgrind",
            f"--callgrind-out-file={out_file}",
            "--collect-jumps=no",
            str(binary),
        ]
    started = time.monotonic()
    code, cpu, stdout, stderr = run_process(
        argv, script_for(workload, profile=profile), work, env, timeout_s(workload, profile)
    )
    text_out = stdout.decode("utf-8", "replace")
    text_err = stderr.decode("utf-8", "replace")
    (work / "sim.stdout").write_text(text_out)
    (work / "sim.stderr").write_text(text_err)
    frames = [int(n) for n in FRAME_RE.findall(text_out + "\n" + text_err)]
    return {
        "code": code,
        "cpu_s": cpu,
        "wall_s": time.monotonic() - started,
        "frames_ms": frames,
        "stderr": text_err,
    }


def check_run(workload, work, result, floor=None):
    errors = []
    if result["code"] != 0:
        errors.append(f"exit {result['code']}")
    if "sim: quit" not in result["stderr"]:
        errors.append("did not reach sim: quit")
    if "sim: screenshot failed" in result["stderr"] or "sim: screenshot timed out" in result["stderr"]:
        errors.append("screenshot failed")
    if "sim: unknown command" in result["stderr"]:
        errors.append("unknown command")
    screens = {}
    details = {}
    for name, want in expected_screens(workload).items():
        path = work / f"{name}.png"
        if not path.exists():
            errors.append(f"missing {name}.png")
            screens[name] = "missing"
            continue
        kind, info = screen_kind(path)
        screens[name] = kind
        details[name] = info
        if kind != want:
            errors.append(f"{name} is {kind}, wanted {want} ({info})")
    need = min_frames(workload) if floor is None else floor
    if need and len(result["frames_ms"]) < need:
        errors.append(f"{len(result['frames_ms'])} frames, wanted at least {need}")
    return errors, screens, details


def summarize(values):
    if not values:
        return {"n": 0, "median": None, "min": None, "max": None}
    return {"n": len(values), "median": median(values), "min": min(values), "max": max(values)}


def ranges_overlap(left, right):
    if not left or not right:
        return True
    return min(left) <= max(right) and min(right) <= max(left)


def u_stat(left, right):
    """Mann-Whitney U for left, pairs where a left value is greater."""
    total = 0.0
    for x in left:
        for y in right:
            if x > y:
                total += 1.0
            elif x == y:
                total += 0.5
    return total


def exact_p(left, right):
    """Two-sided exact Mann-Whitney p on the observed values."""
    pooled = list(left) + list(right)
    n = len(left)
    nm = n * len(right)
    observed = u_stat(left, right)
    observed_ext = min(observed, nm - observed)
    total = 0
    extreme = 0
    for comb in combinations(range(len(pooled)), n):
        chosen = set(comb)
        sample_a = [pooled[i] for i in comb]
        sample_b = [pooled[i] for i in range(len(pooled)) if i not in chosen]
        u = u_stat(sample_a, sample_b)
        total += 1
        if min(u, nm - u) <= observed_ext + 1e-9:
            extreme += 1
    return observed, (extreme / total if total else None)


def verdict_for(a_values, b_values, errors_a, errors_b, runs):
    if errors_a or errors_b or len(a_values) < runs or len(b_values) < runs:
        return "inconclusive", None, None
    if ranges_overlap(a_values, b_values):
        return "no measurable difference", None, None
    u, p = exact_p(a_values, b_values)
    # Complete separation with these run counts is a small exact p. A larger p
    # means the rank-sum does not support calling a winner.
    if p is None or p >= 0.05:
        return "no measurable difference", u, p
    med_a = median(a_values)
    med_b = median(b_values)
    if med_b < med_a:
        label = "B faster"
    elif med_b > med_a:
        label = "B slower"
    else:
        label = "no measurable difference"
    return label, u, p


def fmt_stats(stats, digits):
    if not stats or not stats["n"]:
        return "n/a"
    return f"{stats['median']:.{digits}f} ({stats['min']:.{digits}f}-{stats['max']:.{digits}f})"


def print_table(report):
    header = f"{'workload':<8} {'metric':<10} {'A median (range)':<28} {'B median (range)':<28} {'n':>3} {'err':>7}  verdict"
    print(header)
    for name, block in report["workloads"].items():
        for metric, digits in (("cpu_s", 3), ("frame_ms", 1)):
            err = f"{block['errors']['A']}/{block['errors']['B']}"
            n = block[metric]["A"]["n"]
            print(
                f"{name:<8} {metric:<10} {fmt_stats(block[metric]['A'], digits):<28} "
                f"{fmt_stats(block[metric]['B'], digits):<28} {n:>3} {err:>7}  {block['verdict'][metric]}"
            )
            extra = block["verdict"].get(metric + "_rank")
            if extra:
                print(f"         rank-sum U(A>B)={extra['u']:.1f} two-sided p={extra['p']:.4f}")


def profile_top(out_file):
    """Self instruction counts from a callgrind file.

    callgrind_annotate drops every function under its threshold, and with this
    binary that hid all but one symbol. Sum the cost lines ourselves. A cost
    line after `calls=` is the callee's inclusive cost, so it is not self time.
    """
    names = {}
    self_ir = {}
    fn = None
    skip = False

    def named(token):
        if token.startswith("("):
            if " " in token:
                key, name = token.split(" ", 1)
                names[key] = name
                return name
            return names.get(token, token)
        return token

    for raw in Path(out_file).read_text(errors="replace").splitlines():
        line = raw.strip()
        if line.startswith("cfn=") or line.startswith("fn="):
            resolved = named(line.split("=", 1)[1])
            if line.startswith("fn="):
                fn = resolved
        elif line.startswith("calls="):
            skip = True
        elif line and (line[0].isdigit() or line[0] in "+-*"):
            cost = int(line.split()[-1])
            if skip:
                skip = False
                continue
            if fn:
                self_ir[fn] = self_ir.get(fn, 0) + cost
    total = sum(self_ir.values()) or 1
    ranked = sorted(self_ir.items(), key=lambda item: item[1], reverse=True)[:5]
    top = [{"self_pct": round(100.0 * ir / total, 2), "where": name} for name, ir in ranked]
    return top, ""


def profile_workload(binary, workload, side):
    work = OUT / "profile" / workload
    result = execute(binary, workload, work, profile=True)
    out_file = work / "callgrind.out"
    top = []
    note = ""
    if out_file.exists():
        top, note = profile_top(out_file)
    else:
        note = "callgrind produced no output file"
    # Screen check is informational. The Ir shares are not a timed result.
    errors, screens, _details = check_run(workload, work, result, floor=0)
    return {
        "side": side,
        "tool": "callgrind",
        "reason": "perf is not available for kernel " + os.uname().release,
        "shortened": True,
        "screens": screens,
        "errors": errors,
        "top": top,
        "note": note.strip(),
    }


def one_run(side, binary, workload, index):
    work = OUT / "runs" / f"{workload}-{side}-{index}"
    load = loadavg()
    result = execute(binary, workload, work, profile=False)
    errors, screens, details = check_run(workload, work, result)
    frames = result["frames_ms"]
    record = {
        "side": side,
        "index": index,
        "cpu_s": round(result["cpu_s"], 6),
        "wall_s": round(result["wall_s"], 3),
        "frame_n": len(frames),
        "frame_median_ms": median(frames),
        "frames_ms": frames,
        "screens": screens,
        "screen_detail": details,
        "errors": errors,
        "load": load,
    }
    status = "ok" if not errors else "ERROR"
    frame_med = f"{record['frame_median_ms']:.0f}" if record["frame_median_ms"] is not None else "-"
    print(
        f"{status:5} {workload} {side}{index} cpu={record['cpu_s']:.3f}s "
        f"frames={record['frame_n']} frame_med={frame_med}ms screens={screens} load={load}",
        flush=True,
    )
    for err in errors:
        print(f"      {err}", flush=True)
    return record


def measure(bin_a, bin_b, runs, workload_names, do_profile):
    OUT.mkdir(parents=True, exist_ok=True)
    report = {
        "claim": "With AURELIUS_SIM_LAYOUT=0, B's sim-only hooks add no measurable CPU versus A on home and reader.",
        "metric": "process user+sys seconds from os.wait4. Waits are excluded. Wall time is not the result.",
        "frame_timer": "GfxRenderer displayBuffer log, 1 ms resolution. Per run, the median of those lines.",
        "bins": {"A": str(bin_a), "B": str(bin_b)},
        "runs_requested": runs,
        "layout": "AURELIUS_SIM_LAYOUT=0",
        "host": {"nproc": os.cpu_count(), "load_start": loadavg(), "kernel": os.uname().release},
        "workloads": {},
        "profiles": {},
    }
    for workload in workload_names:
        records = []
        for index in range(1, runs + 1):
            records.append(one_run("A", bin_a, workload, index))
            records.append(one_run("B", bin_b, workload, index))
        by_side = {"A": [r for r in records if r["side"] == "A"], "B": [r for r in records if r["side"] == "B"]}
        block = {"runs": records, "errors": {}, "cpu_s": {}, "frame_ms": {}, "verdict": {}}
        clean = {}
        frame_clean = {}
        for side in ("A", "B"):
            block["errors"][side] = sum(1 for r in by_side[side] if r["errors"])
            clean[side] = [r["cpu_s"] for r in by_side[side] if not r["errors"]]
            frame_clean[side] = [r["frame_median_ms"] for r in by_side[side] if not r["errors"] and r["frame_median_ms"] is not None]
            block["cpu_s"][side] = summarize(clean[side])
            block["frame_ms"][side] = summarize(frame_clean[side])
        for metric, values in (("cpu_s", clean), ("frame_ms", frame_clean)):
            label, u, p = verdict_for(values["A"], values["B"], block["errors"]["A"], block["errors"]["B"], runs)
            block["verdict"][metric] = label
            if u is not None:
                block["verdict"][metric + "_rank"] = {"u": u, "p": p}
        # Drop the raw per-frame lists from the on-disk copy after the summary
        # is computed. The run files keep sim.stdout if a number needs a re-read.
        for record in records:
            record.pop("frames_ms", None)
        report["workloads"][workload] = block
        if do_profile:
            cpu_label = block["verdict"]["cpu_s"]
            if cpu_label == "B faster":
                side, binary = "A", bin_a
            else:
                side, binary = "B", bin_b
            print(f"profile {workload} on {side} with callgrind, shortened workload", flush=True)
            report["profiles"][workload] = profile_workload(binary, workload, side)
            for row in report["profiles"][workload]["top"]:
                print(f"    {row['self_pct']:6.2f}%  {row['where']}", flush=True)
    (OUT / "results.json").write_text(json.dumps(report, indent=1) + "\n")
    print()
    print_table(report)
    print(f"wrote {OUT / 'results.json'}")
    failed = any(block["errors"]["A"] or block["errors"]["B"] for block in report["workloads"].values())
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description="Compare home and reader loop CPU of two sim binaries.")
    parser.add_argument("--a", required=True, type=Path)
    parser.add_argument("--b", required=True, type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--workload", choices=("home", "reader", "all"), default="all")
    parser.add_argument("--no-profile", action="store_true")
    args = parser.parse_args()
    if args.runs < 1:
        print("bench: --runs must be at least 1", file=sys.stderr)
        return 2
    for label, path in (("A", args.a), ("B", args.b)):
        if not path.is_file():
            print(f"bench: missing binary {label}: {path}", file=sys.stderr)
            return 2
    names = ["home", "reader"] if args.workload == "all" else [args.workload]
    return measure(args.a.resolve(), args.b.resolve(), args.runs, names, do_profile=not args.no_profile)


if __name__ == "__main__":
    sys.exit(main())
