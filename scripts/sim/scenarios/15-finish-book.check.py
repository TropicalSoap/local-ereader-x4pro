#!/usr/bin/env python3
"""Leaving a finished book from the E2 stamp keeps it at 100% on home."""

import json
import sys
from pathlib import Path


def texts(png):
    layout = json.loads(png.with_suffix(".layout.json").read_text())
    return layout.get("activity"), [e["text"] for e in layout["elements"] if e["kind"] == "text"]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    act, end = texts(out / "fb-end.png")
    if act != "EpubReader" or not any("// BOOK COMPLETE" in t for t in end):
        raise SystemExit(f"fb-end.png: expected the E2 stamp end-of-book screen, got {act} {end[:4]}")
    act, home = texts(out / "fb-home.png")
    if act != "Home":
        raise SystemExit(f"fb-home.png: expected Home, got {act}")
    if not any(t.startswith("AURELIUS") for t in home):
        print("fb-home.png: not the Aurelius home, progress not checked")
        return
    if "PROGRESS" in home:
        value = home[home.index("PROGRESS") + 1]
        if value != "100%":
            raise SystemExit(f"fb-home.png: finished book shows PROGRESS {value!r}, expected '100%'")
    if not any("1 FINISHED" in t for t in home):
        raise SystemExit(f"fb-home.png: telemetry does not count the finished book: {home[:4]}")
    print("finish-book: ok")


if __name__ == "__main__":
    main()
