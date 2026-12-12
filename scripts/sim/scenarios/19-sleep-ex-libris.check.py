#!/usr/bin/env python3
"""Verify S2 Ex Libris sleep card renders book, chapter, progress, stats, and footer."""

import json
import sys
from pathlib import Path


def texts(png_path: Path) -> list[str]:
    lj = Path(str(png_path).replace(".png", ".layout.json"))
    data = json.loads(lj.read_text())
    return [item.get("text", "") for item in data.get("elements", []) if item.get("text")]


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    got = texts(out / "sleep-ex-libris.png")
    joined = " | ".join(got)
    for needle in (
        "AURELIUS // EX LIBRIS",
        "// CURRENTLY READING",
        "Frankenstein",
        "Mary Shelley",
        "CHAPTER 1",
        "13%",
        "3 / 15 PAGES",
        "STREAK",
        "TODAY",
        "ASLEEP  //  PRESS POWER TO WAKE",
    ):
        if needle not in joined:
            raise SystemExit(f"missing {needle!r} on sleep-ex-libris: {joined}")
    print("sleep-ex-libris: ok")


if __name__ == "__main__":
    main()
