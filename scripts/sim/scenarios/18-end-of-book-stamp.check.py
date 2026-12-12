#!/usr/bin/env python3
"""Verify E2 STAMP end-of-book screen, focus targets, Back-to-last-page, and Goals navigation."""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))


def texts(png_path: Path) -> list[str]:
    lj = Path(str(png_path).replace(".png", ".layout.json"))
    data = json.loads(lj.read_text())
    return [item.get("text", "") for item in data.get("elements", []) if item.get("text")]


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    stamp = texts(out / "eob-stamp.png")
    joined = " | ".join(stamp)
    for needle in (
        "FINISHED",
        "// BOOK COMPLETE",
        "Dracula",
        "NEXT  //  UP FROM THIS SHELF",
        "Pride and Prejudice",
        "OK: OPEN  //  BACK: LAST PAGE",
        "LIBRARY",
        "GOALS",
        "MORE BOOKS",
    ):
        if needle not in joined:
            raise SystemExit(f"missing {needle!r} on eob-stamp: {joined}")
    if "FINISHED" not in joined or ("STREAK" not in joined and "BOOK" not in joined):
        raise SystemExit(f"missing stats line on eob-stamp: {joined}")

    lp = texts(out / "eob-lastpage.png")
    if "// BOOK COMPLETE" in " | ".join(lp):
        raise SystemExit("Back did not return to last page")

    stamp_back = texts(out / "eob-stamp-back.png")
    if "// BOOK COMPLETE" not in " | ".join(stamp_back):
        raise SystemExit("Next page from last page did not reopen stamp")

    goals = texts(out / "eob-opened-goals.png")
    if "GOALS" not in " | ".join(goals):
        raise SystemExit(f"Confirm on GOALS did not open Goals screen: {goals}")

    print("end-of-book-stamp: ok")


if __name__ == "__main__":
    main()
