#!/usr/bin/env python3
"""History kicker/title and Device title/subtitle stay separated."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pnggray import load_gray, require_gap, require_portrait
from walkcheck import hud_header, is_hud

MIN_GAP = 4


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    history = out / "d-history.png"
    width, height, rows = load_gray(history)
    require_portrait(history, width, height)
    if is_hud(history):
        header = hud_header(history)
        if header != "HISTORY":
            raise SystemExit(f"{history}: expected AURELIUS // HISTORY, got {header!r}")
        print(f"{history}: HUD history header {header}")
    else:
        # Below the header rule and above the first history row.
        gap = require_gap(history, rows, 12, 220, 60, 120, MIN_GAP)
        print(f"{history}: header gap {gap}px")

    device = out / "c-device.png"
    width, height, rows = load_gray(device)
    require_portrait(device, width, height)
    if is_hud(device):
        header = hud_header(device)
        if header != "DEVICE":
            raise SystemExit(f"{device}: expected AURELIUS // DEVICE, got {header!r}")
        print(f"{device}: HUD device header {header}")
    else:
        # Unselected row 1. Row 0 is a solid selection fill, so it has no gap.
        gap = require_gap(device, rows, 18, 280, 128, 184, MIN_GAP)
        print(f"{device}: row gap {gap}px")
    print("history-device: ok")


if __name__ == "__main__":
    main()
