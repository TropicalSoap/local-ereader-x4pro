#!/usr/bin/env python3
"""Chapter Complete > Bookmarks: every button, and the page the reader returns to and saves.

Chapter 1 of the book has 8 pages and one bookmark, on page 3. The reader must come back from Bookmarks
(Back, or a tap) to the same stamp, and then Last Page, Left and Back must all land on page 8/8, with
page 8 saved, not page 1. Picking the bookmark must land on page 3 and save that.
"""

import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import powercut  # noqa: E402

CARDS = {1: 1, 161: 2, 321: 3}  # focus fill x -> card index: NEXT CH, BOOKMARKS, LAST PAGE


def frame(out: Path, name: str):
    return json.loads((out / f"{name}.layout.json").read_text())


def texts(data) -> list[str]:
    return [e.get("text", "") for e in data["elements"] if e.get("text")]


def footer(out: Path, name: str) -> str:
    data = frame(out, name)
    if data.get("activity") != "EpubReader":
        raise SystemExit(f"{name}: expected the reader, got {data.get('activity')}")
    for t in texts(data):
        if "/" in t and t.replace("/", "").isdigit():
            return t
    raise SystemExit(f"{name}: no page footer in {texts(data)}")


def focus(out: Path, name: str) -> int:
    data = frame(out, name)
    # The focused card is a fill in the opposite colour to the bar behind it: white on Dark,
    # black on Light. Judging by "white" alone counted the Light bar itself (a full-width white fill).
    bar = [e for e in data["elements"] if e["kind"] == "fill" and e["x"] == 0 and e["y"] >= 744 and e["w"] >= 400]
    if len(bar) != 1:
        raise SystemExit(f"{name}: expected one full-width bar fill, got {len(bar)}")
    xs = [e["x"] for e in data["elements"] if e["kind"] == "fill" and e["y"] >= 744 and e["h"] >= 50 and e["w"] < 400 and e["color"] != bar[0]["color"]]
    if len(xs) != 1 or xs[0] not in CARDS:
        raise SystemExit(f"{name}: expected one focused card, got fills at {xs}")
    return CARDS[xs[0]]


def on_stamp(out: Path, name: str) -> None:
    data = frame(out, name)
    if data.get("activity") != "EpubReader" or "// CHAPTER COMPLETE" not in texts(data):
        raise SystemExit(f"{name}: expected the Chapter Complete stamp, got {data.get('activity')} {texts(data)[:5]}")


def on_list(out: Path, name: str) -> None:
    data = frame(out, name)
    if data.get("activity") != "EpubReaderBookmarks" or "Bookmarked page three" not in texts(data):
        raise SystemExit(f"{name}: expected the Bookmarks list, got {data.get('activity')} {texts(data)[:5]}")


def main() -> None:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")

    if footer(out, "ib-p8") != "8/8":
        raise SystemExit("ib-p8: setup should end on the last page")
    on_stamp(out, "ib-int")
    # Up / Down: wrap in both directions and walk the three cards.
    for name, card in (("ib-int", 1), ("ib-up-wrap", 3), ("ib-down-1", 1), ("ib-down-2", 2), ("ib-down-3", 3), ("ib-up-1", 2)):
        on_stamp(out, name)
        if focus(out, name) != card:
            raise SystemExit(f"{name}: expected card {card} focused, got {focus(out, name)}")

    # Confirm on BOOKMARKS opens the list; Back (cancel) returns to the same stamp.
    on_list(out, "ib-list")
    on_stamp(out, "ib-int-cancel")
    on_stamp(out, "ib-int-cancel2")
    # Last Page / Left / Back after cancel: the last page, not page 1, and it is what a reopen shows.
    for name in ("ib-lastpage", "ib-lastpage-reopen", "ib-left", "ib-left-reopen", "ib-back", "ib-back-reopen"):
        if footer(out, name) != "8/8":
            raise SystemExit(f"{name}: expected 8/8 after Bookmarks > cancel, got {footer(out, name)}")
    # A tap on the BOOKMARKS card opens the list too.
    on_list(out, "ib-tap-list")
    # Right after cancel goes on to Chapter 2.
    if footer(out, "ib-next") != "1/8" or "Ford" not in texts(frame(out, "ib-next")):
        raise SystemExit(f"ib-next: expected Chapter 2 page 1, got {texts(frame(out, 'ib-next'))[:6]}")
    # Picking the bookmark goes to page 3 of Chapter 1 and that is what is saved.
    on_list(out, "ib-pick-list")
    for name in ("ib-jump", "ib-jump-reopen"):
        if footer(out, name) != "3/8" or "GATE" not in " ".join(texts(frame(out, name))).upper():
            raise SystemExit(f"{name}: expected Chapter 1 page 3/8, got {footer(out, name)} {texts(frame(out, name))[:6]}")

    card = os.environ.get("AURELIUS_SIM_SD")
    if card:
        cache = powercut.progress_dir(Path(card))
        newest = powercut.slots(cache)[0]
        if powercut.footer_of(newest[2]) != "3/8" or int.from_bytes(newest[2][0:2], "little") != 0:
            raise SystemExit(f"saved position is {powercut.footer_of(newest[2])} of spine {int.from_bytes(newest[2][0:2], 'little')}, expected 3/8 of spine 0")

    print("interlude-bookmarks: ok")


if __name__ == "__main__":
    main()
