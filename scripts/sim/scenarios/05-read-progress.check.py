#!/usr/bin/env python3
"""A page turn puts a meter under the author without dropping the cover."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pnggray import load_gray, require_portrait
from walkcheck import require_progress, require_shelf


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    reader = out / "b-reader-page3.png"
    width, height, rows = load_gray(reader)
    require_portrait(reader, width, height)
    from walkcheck import is_hud, layout_activity
    if is_hud(reader) or layout_activity(reader) == "EpubReader":
        print(f"{reader}: HUD/EpubReader")
    else:
        rule = sum(1 for value in rows[55] if value < 128)
        if rule >= 200:
            raise SystemExit(f"{reader}: still on the shelf, not the reader")
    require_shelf(out / "b-shelf.png")
    require_progress(out / "b-shelf.png", out / "b-shelf-after-read.png")
    print("read-progress: ok")


if __name__ == "__main__":
    main()
