#!/usr/bin/env python3
"""Verify R3 Chapter Complete interlude, focus moves, Left/Right, long title, E2 handoff, and toggle off."""

import json
import sys
from pathlib import Path


def texts(png_path: Path) -> list[str]:
    lj = Path(str(png_path).replace(".png", ".layout.json"))
    data = json.loads(lj.read_text())
    return [item.get("text", "") for item in data.get("elements", []) if item.get("text")]


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")

    ch1_int = " | ".join(texts(out / "ci-interlude-ch1.png"))
    for needle in (
        "CHAPTER 1",
        "// CHAPTER COMPLETE",
        "Down the Rabbit-Hole",
        "Lewis Carroll",
        "// THIS CHAPTER",
        "14% BOOK",
        "TIME",
        "PAGES",
        "TODAY",
        "NEXT  //  CHAPTER 2",
        "The Pool of Tears",
        "RIGHT: CONTINUE   //   LEFT: LAST PAGE",
        "NEXT CH",
        "BOOKMARKS",
        "LAST PAGE",
    ):
        if needle not in ch1_int:
            raise SystemExit(f"missing {needle!r} on ci-interlude-ch1: {ch1_int}")

    for name in ("ci-back-lastpage.png", "ci-left-lastpage.png"):
        joined = " | ".join(texts(out / name))
        if "// CHAPTER COMPLETE" in joined:
            raise SystemExit(f"{name} stayed on interlude instead of returning to Ch1")
        if "DOWN THE RABBIT-HOLE" not in joined:
            raise SystemExit(f"{name} did not return to Ch1 page: {joined}")

    ch2 = " | ".join(texts(out / "ci-ch2.png"))
    if "// CHAPTER COMPLETE" in ch2 or "THE POOL OF TEARS" not in ch2:
        raise SystemExit(f"ci-ch2 did not advance into Ch2: {ch2}")

    ch5_long = " | ".join(texts(out / "ci-interlude-ch5-long.png"))
    if "// CHAPTER COMPLETE" not in ch5_long or "Advice from a Caterpillar" not in ch5_long:
        raise SystemExit(f"ci-interlude-ch5-long missing long title interlude: {ch5_long}")

    book_end = " | ".join(texts(out / "ci-book-end.png"))
    if "// BOOK COMPLETE" not in book_end or "// CHAPTER COMPLETE" in book_end:
        raise SystemExit(f"ci-book-end should show E2 book complete, not chapter interlude: {book_end}")

    s_on = " | ".join(texts(out / "ci-settings-row.png"))
    s_off = " | ".join(texts(out / "ci-settings-off.png"))
    if "Chapter Complete" not in s_on or "Off" not in s_off:
        raise SystemExit(f"settings toggle check failed: on={s_on!r}, off={s_off!r}")

    off_turn = " | ".join(texts(out / "ci-toggle-off-turn.png"))
    if "// CHAPTER COMPLETE" in off_turn:
        raise SystemExit(f"interlude still appeared with chapterInterlude off: {off_turn}")

    print("chapter-interlude: ok")


if __name__ == "__main__":
    main()
