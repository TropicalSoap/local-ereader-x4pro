#!/usr/bin/env python3
"""Carousel home status strip keeps finished + streak counts without '...' truncation."""

import json
import sys
from pathlib import Path


def texts(png):
    layout = json.loads(png.with_suffix(".layout.json").read_text())
    return layout.get("activity"), [e["text"] for e in layout["elements"] if e["kind"] == "text"]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    act, home = texts(out / "cs-home.png")
    if act != "Home":
        raise SystemExit(f"cs-home.png: expected Home, got {act}")
    if not any(t.startswith("AURELIUS") for t in home):
        print("cs-home.png: not Aurelius home, skipping HUD strip check")
        return
    bat_lines = [t for t in home if "BOOK" in t or "BKS" in t]
    if not bat_lines:
        raise SystemExit(f"cs-home.png: telemetry strip missing book count: {home[:6]}")
    strip = bat_lines[0]
    if "..." in strip or strip.endswith("/"):
        raise SystemExit(f"cs-home.png: telemetry strip truncated: {strip!r}")
    if "1 FINISHED" not in strip and "1 DONE" not in strip:
        raise SystemExit(f"cs-home.png: telemetry strip missing finished count: {strip!r}")
    if "1D" not in strip:
        raise SystemExit(f"cs-home.png: telemetry strip missing streak count: {strip!r}")
    print(f"carousel-strip: ok ({strip!r})")


if __name__ == "__main__":
    main()
