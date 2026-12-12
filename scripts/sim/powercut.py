#!/usr/bin/env python3
"""Power-cut checks for the saved reading position.

The reader saves progress into two slot files, progress.a and progress.b,
each a 32-byte record with a sequence number and a CRC-32. A save overwrites
the older slot in place. This script reads a few pages on a fresh card (so
both slots hold a save), then leaves the card the way each kind of power cut
or card fault would and boots again:

  torn-newest-slot           the newest slot cut short mid-write
  corrupt-newest-slot        the newest slot full length, one byte wrong
  both-slots-garbage         neither slot valid, legacy progress.bin present

and, for cards written by older firmware (progress.bin + progress.bin.tmp):

  legacy-only                just progress.bin (first boot after upgrading)
  between-remove-and-rename  only a complete progress.bin.tmp
  torn-temp                  progress.bin plus a half-written temp beside it
  empty-final                a zero-byte progress.bin plus a complete temp

and one for moving a finished book to /read (Move finished books on):

  finish-move-cut            power lost after the book rename, before its
                             cache folder (named by a hash of the book path)
                             was renamed; the next boot must finish the move
                             from the journal so the book keeps its cache

The reopened book must land on the expected page (the previous good save
when the newest slot is damaged, else the last save), and the home screen
must show that book's progress.

The second half covers the JSON files you would hate to lose: settings,
recent books, the reading log, bookmarks, highlights and the last-open-book
state. The simulator build can stop dead at each step of a save
(AURELIUS_SIM_CUT=persist:<file>:<step>, see PersistableStore.cpp):

  tmp-partial   half of the new file written to the temp copy
  tmp-written   the temp copy complete, the live file untouched
  bak-removed   the old backup deleted, the live file untouched
  rotated       the live file renamed to .bak, the new one not yet published
  published     the new file in place

For each file and step the card must hold a readable copy that is exactly
the old version or the new one (never empty, torn or back to defaults), the
device must boot from it, and it must still be old-or-new after that boot.

A later section covers the highlights vault (all.md). A save writes a temp
file and then publishes it; the simulator can stop at each step with
AURELIUS_SIM_CUT=highlights-vault:<step>. After the cut, and again after
reboot, a complete old or new all.md must still be on the card, and the
device must still boot.

  AURELIUS_SIM_BIN=.pio/build/sim/program python3 scripts/sim/powercut.py
"""

import json
import os
import shutil
import subprocess
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pnggray import load_gray  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_POWERCUT_OUT", ROOT / "sim-out" / "powercut"))
SAMPLE = ROOT / "test" / "fixtures" / "books" / "pride-and-prejudice-sample.epub"
STYLE = int(os.environ.get("AURELIUS_STYLE", "0"))

READ = """wait 2000
press confirm
wait 1500
press right
wait 700
press right
wait 700
press right
wait 700
screenshot read.png
press back
wait 800
screenshot home-after-read.png
quit
"""

REOPEN = """wait 2000
screenshot home-reboot.png
press confirm
wait 1500
screenshot reopen.png
quit
"""


def run(card, out, script, cut=None, **extra_env):
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, AURELIUS_SIM_SD=str(card), AURELIUS_SIM_OUT=str(out))
    env.pop("AURELIUS_SIM_CUT", None)
    env.update(extra_env)
    if cut:
        env["AURELIUS_SIM_CUT"] = cut
    proc = subprocess.run([str(BIN)], input=script, text=True, cwd=out, env=env, capture_output=True, timeout=120)
    (out / "sim.log").write_text(proc.stdout + proc.stderr)
    if proc.returncode != 0:
        raise SystemExit(f"{out}: simulator exited {proc.returncode}")
    return proc.stdout + proc.stderr


def footer_page(png):
    """The reader's N/M chapter-page text, or None."""
    layout = json.loads(png.with_suffix(".layout.json").read_text())
    if layout.get("activity") != "EpubReader":
        raise SystemExit(f"{png}: expected the reader, got {layout.get('activity')!r}")
    for e in layout["elements"]:
        t = e.get("text", "")
        if e["kind"] == "text" and e["y"] > layout["height"] - 80 and "/" in t and t.replace("/", "").isdigit():
            return t
    return None


def texts(png):
    layout = json.loads(png.with_suffix(".layout.json").read_text())
    return [e["text"] for e in layout["elements"] if e["kind"] == "text"]


def progress_dir(card):
    found = sorted(card.glob(".crosspoint/*/progress.a"))
    if len(found) != 1:
        raise SystemExit(f"{card}: expected one progress.a, found {found}")
    return found[0].parent


def fresh_card(card):
    shutil.rmtree(card, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    shutil.copy(SAMPLE, card / SAMPLE.name)
    settings = {"uiTheme": 6, "aureliusStyle": STYLE, "aureliusThemeMigrated": 1}
    (card / ".crosspoint" / "settings.json").write_text(json.dumps(settings))


def slot(path):
    """(seq, payload) of a valid slot record, else None."""
    b = path.read_bytes() if path.exists() else b""
    if len(b) < 32 or b[:3] != b"AP\x01" or not 0 < b[3] <= 16:
        return None
    if int.from_bytes(b[24:28], "little") != zlib.crc32(b[:24]):
        return None
    return int.from_bytes(b[4:8], "little"), b[8 : 8 + b[3]]


def slots(cache):
    """[(path, seq, payload)] of the valid slots, newest first."""
    got = [(p, *s) for p in (cache / "progress.a", cache / "progress.b") if (s := slot(p))]
    return sorted(got, key=lambda t: t[1], reverse=True)


def footer_of(payload):
    """The N/M chapter-page footer a saved EPUB record reopens on."""
    page = int.from_bytes(payload[2:4], "little")
    count = int.from_bytes(payload[4:6], "little")
    return f"{page + 1}/{count}"


def drop_slots(cache):
    for name in ("progress.a", "progress.b"):
        (cache / name).unlink(missing_ok=True)


def cut_torn_newest(cache):
    newest, older = slots(cache)
    newest[0].write_bytes(newest[0].read_bytes()[:11])
    return footer_of(older[2])


def cut_corrupt_newest(cache):
    newest, older = slots(cache)
    b = bytearray(newest[0].read_bytes())
    b[10] ^= 0x40  # one flipped bit in the page number
    newest[0].write_bytes(bytes(b))
    return footer_of(older[2])


def cut_both_garbage(cache):
    payload = slots(cache)[0][2]
    (cache / "progress.bin").write_bytes(payload)
    (cache / "progress.a").write_bytes(b"\x41" * 32)
    (cache / "progress.b").write_bytes(b"\x00" * 32)
    return footer_of(payload)


def cut_legacy_only(cache):
    payload = slots(cache)[0][2]
    drop_slots(cache)
    (cache / "progress.bin").write_bytes(payload)
    return footer_of(payload)


def cut_between_remove_and_rename(cache):
    payload = slots(cache)[0][2]
    drop_slots(cache)
    (cache / "progress.bin.tmp").write_bytes(payload)
    return footer_of(payload)


def cut_torn_temp(cache):
    payload = slots(cache)[0][2]
    drop_slots(cache)
    (cache / "progress.bin").write_bytes(payload)
    # A later save stopped after 3 bytes of a record pointing somewhere else.
    (cache / "progress.bin.tmp").write_bytes(bytes([0x7F, 0x00, 0x09]))
    return footer_of(payload)


def cut_empty_final(cache):
    payload = slots(cache)[0][2]
    drop_slots(cache)
    (cache / "progress.bin.tmp").write_bytes(payload)
    (cache / "progress.bin").write_bytes(b"")
    return footer_of(payload)


# name: (cut, legacy temp must be promoted into progress.bin)
CASES = {
    "torn-newest-slot": (cut_torn_newest, False),
    "corrupt-newest-slot": (cut_corrupt_newest, False),
    "both-slots-garbage": (cut_both_garbage, False),
    "legacy-only": (cut_legacy_only, False),
    "between-remove-and-rename": (cut_between_remove_and_rename, True),
    "torn-temp": (cut_torn_temp, False),
    "empty-final": (cut_empty_final, True),
}



FINISH = (ROOT / "scripts" / "sim" / "scenarios" / "15-finish-book.txt").read_text()


def cache_dirs(card):
    return sorted(p.name for p in (card / ".crosspoint").glob("epub_*") if p.is_dir())


def finish_move_cut(base):
    """Cut power between the book rename and the cache rename of a finished-book move."""
    card = base / "card"
    shutil.rmtree(card, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    (card / "Books").mkdir()
    shutil.copy(SAMPLE, card / "Books" / SAMPLE.name)
    settings = {"uiTheme": 6, "aureliusStyle": STYLE, "aureliusThemeMigrated": 1, "moveFinishedToReadFolder": 1}
    (card / ".crosspoint" / "settings.json").write_text(json.dumps(settings))
    # The sim stops dead right after the book rename (sim-only AURELIUS_SIM_CUT hook).
    run(card, base / "1-finish", FINISH, AURELIUS_SIM_CUT="book-move")
    problems = []
    saved = footer_page(base / "1-finish" / "fb-last-page.png")
    journal = card / ".crosspoint" / "book_move.txt"
    moved = card / "read" / SAMPLE.name
    before = cache_dirs(card)
    if not (journal.exists() and moved.exists() and len(before) == 1):
        return [f"the cut did not land between the renames (journal={journal.exists()}, moved={moved.exists()}, caches={before})"], None
    run(card, base / "2-reopen", REOPEN)
    after = cache_dirs(card)
    if journal.exists():
        problems.append("the move journal is still on the card")
    if len(after) != 1 or after == before:
        problems.append(f"cache folder not moved to the new path: before {before}, after {after}")
    elif not list((card / ".crosspoint" / after[0]).glob("progress.[ab]")):
        problems.append("the moved cache holds no saved position")
    recents = json.loads((card / ".crosspoint" / "recent.json").read_text())["books"]
    if not any(b["path"] == "/read/" + SAMPLE.name for b in recents):
        problems.append(f"recents does not name the moved book: {[b['path'] for b in recents]}")
    if any("No books found" in t for t in texts(base / "2-reopen" / "home-reboot.png")):
        problems.append("home lost the book")
    reopened = footer_page(base / "2-reopen" / "reopen.png")
    if reopened != saved:
        problems.append(f"reopened on {reopened}, expected {saved}")
    return problems, reopened


# ---------------------------------------------------------------------------
# Power cuts mid-save for the JSON user-data files.

SECOND_BOOK = "Second Book.epub"
STEPS = ("tmp-partial", "tmp-written", "bak-removed", "rotated", "published")
OPEN = "wait 2000\npress confirm\nwait 1500\n"
BOOT_ONLY = "wait 2500\nquit\n"


def keys(n, key="down"):
    return f"press {key}\nwait 300\n" * n


def menu_action(downs, page_turn):
    """Open the book, optionally turn a page, run reader-menu row `downs`."""
    turn = "press right\nwait 700\n" if page_turn else ""
    return OPEN + turn + "press confirm\nwait 800\n" + keys(downs) + "press confirm\nwait 1200\nquit\n"


def sig_recents(doc):
    return tuple((b["path"], b.get("progress")) for b in doc.get("books", []))


def sig_log(doc):
    return tuple((d["ymd"], d["pages"]) for d in doc.get("days", []))


def sig_xpaths(key):
    return lambda doc: tuple(e["xpath"] for e in doc.get(key, []))


def seed_recents(card):
    books = [
        {"path": "/Books/" + SAMPLE.name, "title": "Pride and Prejudice (sample)", "author": "Jane", "progress": 17},
        {"path": "/Books/" + SECOND_BOOK, "title": "Second Book", "author": "Someone", "progress": 50},
    ]
    (card / ".crosspoint" / "recent.json").write_text(json.dumps({"books": books}))


def seed_log(card):
    days = [{"ymd": 20260101, "pages": 40}, {"ymd": 20260102, "pages": 25}]
    (card / ".crosspoint" / "reading_log.json").write_text(json.dumps({"days": days}))


# name: (file glob under the card, hook substring, seed, action(cut), signature).
# The seed is None, a function that writes the old file, or a script that
# builds it by using the reader. action(cut) is the script that saves a new
# version; cut=False builds the seed. The reader menu grows a Bookmarks row
# and a Highlights row once the book has some, which moves the rows below.
USER_FILES = {
    "settings": (
        ".crosspoint/settings.json", "settings.json", None,
        lambda cut: menu_action(4, cut), lambda d: d.get("screenInverted"),
    ),
    "recents": (".crosspoint/recent.json", "recent.json", seed_recents, lambda cut: READ, sig_recents),
    "reading-log": (".crosspoint/reading_log.json", "reading_log.json", seed_log, lambda cut: READ, sig_log),
    "bookmarks": (
        ".crosspoint/bookmarks/*.json", "bookmarks/", True,
        lambda cut: menu_action(2 if cut else 1, cut), sig_xpaths("bookmarks"),
    ),
    "highlights": (
        ".crosspoint/highlights/*_*.json", "highlights/", True,
        lambda cut: menu_action(3 if cut else 2, cut), sig_xpaths("highlights"),
    ),
    "last-open-book": (
        ".crosspoint/state.json", "state.json", READ,
        lambda cut: "wait 2000\npress right\nwait 700\npress confirm\nwait 1500\nquit\n",
        lambda d: d.get("openEpubPath"),
    ),
}


def user_card(card):
    """A card with two books and settings for the light Aurelius look (the
    default is dark, so a reset to defaults shows on the home screen)."""
    shutil.rmtree(card, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    (card / "Books").mkdir()
    shutil.copy(SAMPLE, card / "Books" / SAMPLE.name)
    shutil.copy(SAMPLE, card / "Books" / SECOND_BOOK)
    settings = {"uiTheme": 6, "aureliusStyle": 1, "aureliusThemeMigrated": 1, "readerMenuStyle": 0}
    (card / ".crosspoint" / "settings.json").write_text(json.dumps(settings))


def recoverable(card, pattern):
    """(doc, source) of what the firmware would load: the live file if it
    parses, else its .bak; (None, why) when neither does."""
    live = sorted(p for p in card.glob(pattern) if p.exists())
    if len(live) > 1:
        raise SystemExit(f"{card}: {pattern} matched {[p.name for p in live]}")
    base = live[0] if live else None
    if base is None:
        baks = sorted(card.glob(pattern + ".bak"))
        if not baks:
            return None, "no file"
        base = baks[0].with_suffix("")
    for path, source in ((base, "live file"), (base.with_name(base.name + ".bak"), ".bak")):
        try:
            if path.exists() and path.stat().st_size:
                return json.loads(path.read_text()), source
        except ValueError:
            pass
    return None, "live file and .bak both empty or unreadable"


def classify(card, pattern, sig, old, new):
    doc, source = recoverable(card, pattern)
    if doc is None:
        return None, source, "nothing readable on the card: " + source
    got = sig(doc)
    if got == old:
        return "old", source, None
    if got == new:
        return "new", source, None
    return "other", source, f"neither old nor new: {got!r} (old {old!r}, new {new!r})"


def home_is_light(png):
    width, height, rows = load_gray(png)
    light = sum(1 for row in rows for v in row if v > 128)
    return light > width * height // 2


def check_user_file(name):
    pattern, hook, seed, action, sig = USER_FILES[name]
    base = OUT / "user" / name
    card = base / "card"
    user_card(card)
    run(card, base / "seed-boot", BOOT_ONLY)
    if callable(seed):
        seed(card)
        run(card, base / "seed-boot2", BOOT_ONLY)
    elif seed is True:
        run(card, base / "seed-run", action(False))
    elif seed:
        run(card, base / "seed-run", seed)
    old_doc, _ = recoverable(card, pattern)
    if old_doc is None:
        return [f"{name}: seeding left no readable file"]
    old = sig(old_doc)

    control = base / "control-card"
    shutil.rmtree(control, ignore_errors=True)
    shutil.copytree(card, control)
    run(control, base / "control", action(True))
    new_doc, _ = recoverable(control, pattern)
    new = sig(new_doc) if new_doc is not None else None
    if new == old:
        return [f"{name}: the scripted action did not change the file, so the cut cases would prove nothing"]

    problems = []
    for step in STEPS:
        tag = f"{name}/{step}"
        trial = base / step / "card"
        shutil.rmtree(trial, ignore_errors=True)
        shutil.copytree(card, trial)
        run(trial, base / step / "1-cut", action(True), cut=f"persist:{hook}:{step}")
        state, source, bad = classify(trial, pattern, sig, old, new)
        if bad:
            problems.append(f"{tag}: right after the cut: {bad}")
            continue
        expect = "new" if step == "published" else None
        if expect and state != expect:
            problems.append(f"{tag}: save finished but the card holds the {state} version")
        run(trial, base / step / "2-reboot", REOPEN)
        state2, source2, bad = classify(trial, pattern, sig, old, new)
        if bad:
            problems.append(f"{tag}: after reboot: {bad}")
            continue
        if source2 != "live file":
            problems.append(f"{tag}: after reboot the card still relies on {source2}; firmware did not restore it")
        home = base / step / "2-reboot" / "home-reboot.png"
        reopen = base / step / "2-reboot" / "reopen.png"
        for png, want in ((home, "Home"), (reopen, "EpubReader")):
            got = json.loads(png.with_suffix(".layout.json").read_text()).get("activity")
            if got != want:
                problems.append(f"{tag}: after reboot expected {want}, got {got}")
        if not home_is_light(home):
            problems.append(f"{tag}: home came up in the default dark look, so settings were reset")
        if name == "recents" and not any("Pride and Prejudice" in t for t in texts(home)):
            problems.append(f"{tag}: home lost the recent book")
        print(f"powercut user-data {tag}: card {state} ({source}), after reboot {state2} ({source2})", flush=True)
    return problems


def check_user_data():
    names = list(USER_FILES)
    with ThreadPoolExecutor(max_workers=3) as pool:
        results = list(pool.map(check_user_file, names))
    failed = 0
    for name, problems in zip(names, results):
        if problems:
            failed += 1
            for line in problems:
                print(f"powercut user-data {name}: FAIL: {line}")
        else:
            print(f"powercut user-data {name}: ok at all {len(STEPS)} cut points")
    print(f"powercut user-data: {len(names) - failed}/{len(names)} files survived every cut point")
    return failed


# ---------------------------------------------------------------------------
# Power cuts mid-write for the highlights vault (all.md).

VAULT_REL = Path(".crosspoint") / "highlights" / "all.md"
VAULT_STEPS = ("tmp-partial", "tmp-written", "bak-removed", "rotated", "published")
VAULT_MARK = "# Highlights"


def vault_card(card):
    """One book and the classic reader menu, so a highlight is a few keypresses."""
    fresh_card(card)
    path = card / ".crosspoint" / "settings.json"
    data = json.loads(path.read_text())
    data["readerMenuStyle"] = 0
    path.write_text(json.dumps(data))


def add_highlight(first):
    """Open the book, add a highlight. `first` is the first highlight in
    this book (no Highlights row yet). Otherwise turn a page and use the
    row under Highlights."""
    turn = "" if first else "press right\nwait 700\n"
    downs = 2 if first else 3
    return (
        "wait 2000\npress confirm\nwait 1500\n"
        + turn
        + "press confirm\nwait 800\n"
        + "press down\nwait 300\n" * downs
        + "press confirm\nwait 1200\nquit\n"
    )


def read_vault(path):
    """The file's text if it is a complete vault, else None."""
    if not path.exists() or path.stat().st_size == 0:
        return None
    text = path.read_text()
    if not text.startswith(VAULT_MARK):
        return None
    return text


def vault_state(card, old, new):
    """(which, where, problem). which is 'old', 'new', or None."""
    live = read_vault(card / VAULT_REL)
    bak = read_vault(card / (str(VAULT_REL) + ".bak"))
    text, where = (live, "all.md") if live is not None else (bak, "all.md.bak")
    if text is None:
        return None, None, "no complete old or new all.md on the card"
    if text == old:
        return "old", where, None
    if text == new:
        return "new", where, None
    return "other", where, f"vault is neither old nor new ({len(text)} bytes)"


def check_vault():
    base = OUT / "vault"
    card = base / "card"
    vault_card(card)
    run(card, base / "seed-boot", "wait 2000\nquit\n")
    run(card, base / "seed-highlight", add_highlight(True))
    old = read_vault(card / VAULT_REL)
    if old is None:
        return ["seeding left no complete all.md"]

    control = base / "control-card"
    shutil.rmtree(control, ignore_errors=True)
    shutil.copytree(card, control)
    run(control, base / "control", add_highlight(False))
    new = read_vault(control / VAULT_REL)
    if new is None or new == old:
        return ["adding a second highlight did not produce a new complete all.md"]

    problems = []
    for step in VAULT_STEPS:
        tag = f"vault/{step}"
        trial = base / step / "card"
        shutil.rmtree(trial, ignore_errors=True)
        shutil.copytree(card, trial)
        run(trial, base / step / "1-cut", add_highlight(False), cut=f"highlights-vault:{step}")
        which, where, bad = vault_state(trial, old, new)
        if bad:
            problems.append(f"{tag}: right after the cut: {bad}")
            continue
        if step == "published" and which != "new":
            problems.append(f"{tag}: save finished but the card holds the {which} vault")
        run(trial, base / step / "2-reboot", REOPEN)
        which2, where2, bad = vault_state(trial, old, new)
        if bad:
            problems.append(f"{tag}: after reboot: {bad}")
            continue
        live = read_vault(trial / VAULT_REL)
        if live is None:
            problems.append(f"{tag}: after reboot all.md itself is missing or incomplete (had {where2})")
        elif step == "published" and live != new:
            problems.append(f"{tag}: after reboot all.md is not the new export")
        home = base / step / "2-reboot" / "home-reboot.png"
        reopen = base / step / "2-reboot" / "reopen.png"
        for png, want in ((home, "Home"), (reopen, "EpubReader")):
            got = json.loads(png.with_suffix(".layout.json").read_text()).get("activity")
            if got != want:
                problems.append(f"{tag}: after reboot expected {want}, got {got}")
        print(f"powercut {tag}: card {which} ({where}), after reboot {which2} ({where2})", flush=True)
    return problems



def main():
    if not BIN.exists():
        raise SystemExit(f"missing {BIN}: build with pio run -e sim")
    only = os.environ.get("AURELIUS_POWERCUT_ONLY")
    if only == "user-data":
        return 1 if check_user_data() else 0
    if only == "vault":
        problems = check_vault()
        if problems:
            for line in problems:
                print(f"powercut vault: FAIL: {line}")
            print("powercut vault: failed")
            return 1
        print(f"powercut vault: ok at all {len(VAULT_STEPS)} cut points")
        return 0
    failures = 0
    for name, (cut, promotes) in CASES.items():
        base = OUT / name
        card = base / "card"
        fresh_card(card)
        run(card, base / "1-read", READ)
        saved = footer_page(base / "1-read" / "read.png")
        cache = progress_dir(card)
        problems = []
        if len(slots(cache)) != 2:
            problems.append(f"expected two valid slots after reading, found {len(slots(cache))}")
        elif footer_of(slots(cache)[0][2]) != saved:
            problems.append(f"newest slot says {footer_of(slots(cache)[0][2])}, screen showed {saved}")
        want = cut(cache) if not problems else None
        if want:
            run(card, base / "2-reopen", REOPEN)
            reopened = footer_page(base / "2-reopen" / "reopen.png")
            if reopened != want:
                problems.append(f"reopened on {reopened}, expected {want}")
            final = cache / "progress.bin"
            if promotes and (not final.exists() or final.stat().st_size == 0):
                problems.append("progress.bin was not restored from the temp")
            # The home record card reads the same files without changing them.
            page, pages = want.split("/")
            home_want = f"Page {page} of {pages}"
            if not any(t.startswith(home_want) for t in texts(base / "2-reopen" / "home-reboot.png")):
                problems.append(f"home does not say {home_want!r} after the cut")
        if problems:
            failures += 1
            print(f"powercut {name}: FAIL: " + "; ".join(problems))
        else:
            print(f"powercut {name}: ok (page {reopened})")
    problems, reopened = finish_move_cut(OUT / "finish-move-cut")
    if problems:
        failures += 1
        print("powercut finish-move-cut: FAIL: " + "; ".join(problems))
    else:
        print(f"powercut finish-move-cut: ok (page {reopened})")
    total = len(CASES) + 1
    print(f"powercut: {total - failures}/{total} cases kept the reading position")
    failures += check_user_data()
    vault_problems = check_vault()
    if vault_problems:
        failures += 1
        for line in vault_problems:
            print(f"powercut vault: FAIL: {line}")
    else:
        print(f"powercut vault: ok at all {len(VAULT_STEPS)} cut points")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
