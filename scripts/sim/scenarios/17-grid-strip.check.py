#!/usr/bin/env python3
"""17: Grid home shows the G1 top telemetry strip above the covers."""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import CELL_X, grid_coords, has_meter, load, require_meter_clear, selected_frame


def texts(png):
    layout = json.loads(png.with_suffix(".layout.json").read_text())
    return layout.get("activity"), [e for e in layout["elements"] if e["kind"] == "text"]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    home = out / "gs-home.png"
    prog = out / "gs-home-progress.png"
    for p in (home, prog):
        act, els = texts(p)
        if act != "Home":
            raise SystemExit(f"{p.name}: expected Home, got {act}")
        strs = [e["text"] for e in els]
        if not any(t.startswith("AURELIUS") for t in strs):
            print(f"{p.name}: not Aurelius HUD, skipping strip check")
            continue
        strip = [e for e in els if e["y"] >= 64 and e["y"] < 92 and "BOOK" in e["text"]]
        if not strip:
            raise SystemExit(f"{p.name}: missing G1 top status strip in y=64..91: {[(e['y'], e['text']) for e in els[:6]]}")
        if "BOOK" not in strip[0]["text"]:
            raise SystemExit(f"{p.name}: grid strip missing book count: {strip[0]['text']!r}")
        cell_y, _ = grid_coords(p)
        if cell_y != 96:
            raise SystemExit(f"{p.name}: expected HUD grid cell_y=96, got {cell_y}")
        rows = load(p)
        if not selected_frame(rows, CELL_X, cell_y):
            raise SystemExit(f"{p.name}: selected cover frame missing at ({CELL_X}, {cell_y})")
    prog_rows = load(prog)
    if not has_meter(prog_rows, prog):
        raise SystemExit(f"{prog.name}: Now reading panel missing progress meter")
    require_meter_clear(prog, prog_rows)
    _, prog_els = texts(prog)
    if not any("pages left" in e["text"] for e in prog_els):
        raise SystemExit(f"{prog.name}: Now reading panel dropped 'pages left' line: {[e['text'] for e in prog_els[-6:]]}")
    print("grid-strip: ok")


if __name__ == "__main__":
    main()
