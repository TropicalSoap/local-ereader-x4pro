#!/usr/bin/env python3
"""The reader head band shows each chapter's TOC title instead of CHAPTER N."""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import is_hud, layout_activity

# Frame -> (text the kicker must start with, whether the book title must show).
EXPECT = {
    "ct-ch1.png": ("DOWN THE RABBIT-HOLE", False),
    "ct-ch2.png": ("THE POOL OF TEARS", False),
    "ct-ch3.png": ("A CAUCUS-RACE AND A LONG TALE", False),
    # A two-line nav label collapses to one line and is cut with an ellipsis.
    "ct-ch4.png": ("CHAPTER IV. THE RABBIT", False),
    "ct-ch7.png": ("CAF\u00c9 AU LAIT \u2014 \u00c7A VA?", False),
    # A CJK title the HUD font cannot draw falls back to CHAPTER N plus the book.
    "ct-ch8.png": ("CHAPTER 7", True),
}
BOOK = "Alice's"


def header(path):
    layout = json.loads(path.with_suffix(".layout.json").read_text())
    texts = [e for e in layout["elements"] if e["kind"] == "text" and e["y"] < 56]
    return sorted(texts, key=lambda e: e["x"]), layout["width"]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    checked = 0
    for name, (kicker, book) in EXPECT.items():
        frame = out / name
        if layout_activity(frame) != "EpubReader":
            raise SystemExit(f"{frame}: expected the reader, got {layout_activity(frame)!r}")
        if not is_hud(frame):
            print(f"{frame}: not the Aurelius HUD, head band not checked")
            continue
        texts, width = header(frame)
        if not texts or not texts[0]["text"].startswith(kicker):
            raise SystemExit(f"{frame}: kicker {[t['text'] for t in texts]} does not start with {kicker!r}")
        if any("\n" in t["text"] for t in texts):
            raise SystemExit(f"{frame}: newline in the head band")
        has_book = any(t["text"].startswith(BOOK) for t in texts[1:])
        if has_book != book:
            raise SystemExit(f"{frame}: book title shown={has_book}, expected {book}")
        for t in texts:
            if t["x"] + t["w"] > width - 8:
                raise SystemExit(f"{frame}: {t['text']!r} runs to x={t['x'] + t['w']} past the band")
        checked += 1
    print(f"chapter-titles: ok ({checked} frames)")


if __name__ == "__main__":
    main()
