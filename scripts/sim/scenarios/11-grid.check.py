#!/usr/bin/env python3
"""The cover grid moves its frame, shows a meter, and invents a plain cover."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import (
    CELL2_X,
    CELL_H,
    CELL_W,
    CELL_X,
    grid_coords,
    has_meter,
    info_text_bands,
    inner_ink,
    load,
    require_meter_clear,
    selected_frame,
)


def require_selected(path, rows, x, y, label):
    if not selected_frame(rows, x, y):
        raise SystemExit(f"{path}: {label} is not the selected cover")


def require_idle(path, rows, x, y, label):
    if selected_frame(rows, x, y):
        raise SystemExit(f"{path}: {label} still shows the selection frame")


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    home = out / "home.png"
    moved = out / "home-moved.png"
    progress = out / "home-progress.png"
    plain = out / "home-plain.png"
    home_rows = load(home)
    moved_rows = load(moved)
    progress_rows = load(progress)
    plain_rows = load(plain)
    cell_y, plain_y = grid_coords(home)

    require_selected(home, home_rows, CELL_X, cell_y, "first cover")
    require_idle(home, home_rows, CELL2_X, cell_y, "third cover")
    photo = inner_ink(home_rows, CELL_X, cell_y)
    print(f"{home}: photo ink {photo}")
    if photo < 10000:
        raise SystemExit(f"{home}: illustrated cover missing (ink {photo})")

    require_idle(moved, moved_rows, CELL_X, cell_y, "first cover")
    require_selected(moved, moved_rows, CELL2_X, cell_y, "third cover")
    print(f"{moved}: selection moved")

    if has_meter(home_rows, home):
        raise SystemExit(f"{home}: unread book already shows a meter")
    if not has_meter(progress_rows, progress):
        raise SystemExit(f"{progress}: started book has no progress meter")
    require_meter_clear(progress, progress_rows)

    require_selected(plain, plain_rows, CELL_X, plain_y, "plain cover")
    ink = inner_ink(plain_rows, CELL_X, plain_y, CELL_W, CELL_H)
    print(f"{plain}: generated cover ink {ink}")
    if ink < 800 or ink > 9000:
        raise SystemExit(f"{plain}: expected a generated cover, ink {ink}")
    bands = info_text_bands(plain_rows, plain)
    if len(bands) < 2:
        raise SystemExit(f"{plain}: the now-reading panel is empty")
    height = bands[1][1] - bands[1][0] + 1
    print(f"{plain}: panel title band {height}px")
    if height > 36:
        raise SystemExit(f"{plain}: the panel title wrapped instead of ending in an ellipsis ({height}px)")
    print("grid: ok")


if __name__ == "__main__":
    main()
