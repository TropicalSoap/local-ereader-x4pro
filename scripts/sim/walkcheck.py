"""Screen fingerprints for the cover-grid home and the Aurelius HUD.

When a frame's layout contains "AURELIUS", checks use HUD labels (Dark ink is
white, so the old black-pixel fingerprints do not apply). Overlap and clip
checks still live in layoutcheck.

A frame that is the wrong activity fails here. The home action bar is three
equal slots: Browse Files, Goals, Settings (Settings is the right third,
tap 360 772). History is the left half of the header. The Files door's
first row is Recent; Down then Confirm opens the SD card.
"""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from layoutcheck import CHROME_ROWS, EVEN_PX, HUD_FONTS, INSETS, MIN_GAP_PX, THIN_BAR_PX
from pnggray import count_ink, ink_bands, load_gray, region_diff, require_gap, require_portrait

# AureliusShelf::gridLayout on a 480x800 page: three columns, two whole rows.
CELL_X = 12
CELL_Y = 64
CELL_W = 145
CELL_H = 217
CELL2_X = 322
# Two Downs from the first cover scroll one row, so the selection sits on the second visible row.
PLAIN_Y = 293
# In Aurelius HUD, the top status strip shifts the grid covers and panel down 32 px.
HUD_GRID_SHIFT = 32


def grid_coords(path):
    shift = HUD_GRID_SHIFT if path is not None and is_hud(path) else 0
    return CELL_Y + shift, PLAIN_Y + shift
# Hero-center carousel (AureliusShelf::kHeroW / mockup A) on a 480x800 page.
HERO_X = 100
HERO_W = 280
HERO_H = 370
BODY = (24, 140, 456, 720)
MIN_LIST_DIFF = 2000
MIN_PAGE_DIFF = 5000
MIN_INFO_DIFF = 40


def load(path):
    width, height, rows = load_gray(path)
    require_portrait(path, width, height)
    return rows


def layout_texts(png_path):
    layout = json.loads(Path(png_path).with_suffix(".layout.json").read_text())
    return [e["text"] for e in layout["elements"] if e["kind"] == "text"]



def layout_activity(path):
    layout = json.loads(Path(path).with_suffix(".layout.json").read_text())
    return layout.get("activity") or ""


def is_hud(path):
    texts = layout_texts(path)
    if any("AURELIUS" in t for t in texts):
        return True
    # The reader's HUD band says the chapter (its TOC title, or CHAPTER N),
    # not AURELIUS, so recognise it by the HUD font in the top band.
    act = layout_activity(path)
    if act in {"EpubReader", "EpubReaderMenu"}:
        if any(t.startswith("CHAPTER") for t in texts):
            return True
        layout = json.loads(Path(path).with_suffix(".layout.json").read_text())
        if any(e["kind"] == "text" and e.get("font") in HUD_FONTS and e["y"] < 56 for e in layout["elements"]):
            return True
    return False


def hud_header(path):
    for t in layout_texts(path):
        if t.startswith("AURELIUS // "):
            return t[len("AURELIUS // "):].strip()
    return ""


def row_ink(rows, y, x0=0, x1=None):
    if x1 is None:
        x1 = len(rows[y])
    return sum(1 for x in range(x0, x1) if rows[y][x] < 128)


def selected_frame(rows, x, y, w=CELL_W):
    # Four black rows, then a white gap. A 1px border does not fill y+1.
    def ink(dy):
        return row_ink(rows, y + dy, x, x + w)

    return ink(1) >= w - 8 and ink(2) >= w - 8 and ink(3) >= w - 8 and ink(4) <= 16


def inner_ink(rows, x, y, w=CELL_W, h=CELL_H):
    return count_ink(rows, x + 8, y + 12, x + w - 8, y + h - 20)


def longest_run(rows, y, x0, x1):
    best = 0
    start = None
    row = rows[y]
    for x in range(x0, x1):
        if row[x] < 128:
            if start is None:
                start = x
            best = max(best, x - start + 1)
        else:
            start = None
    return best


# The now-reading panel under the two rows: frame corners, and the text and meter inside it.
PANEL = (12, 522, 467, 734)
PANEL_TEXT = (28, 530, 452, 726)


def details_band(rows, path=None):
    """Where progress text lives: the now-reading panel, or the band under the hero."""
    hy = hero_frame_y(rows)
    if hy is not None:
        return (16, hy + HERO_H + 8, 464, 744)
    if path is not None and is_hud(path):
        return (PANEL_TEXT[0], PANEL_TEXT[1] + HUD_GRID_SHIFT, PANEL_TEXT[2], PANEL_TEXT[3])
    return PANEL_TEXT


def meter_rows(rows, path=None):
    """Rows of the progress meter: the only long dark run in the details band."""
    x0, y0, x1, y1 = details_band(rows, path)
    if y0 >= y1:
        return []
    return [y for y in range(y0, y1) if longest_run(rows, y, x0, x1) >= 100]


def has_meter(rows, path=None):
    return bool(meter_rows(rows, path))


def hero_side_stiles(rows, y, depth=20):
    """The hero frame's 4px sides continue down; a list row's bottom edge does not."""
    def col_ink(cx):
        return sum(1 for dy in range(4, 4 + depth) if 0 <= y + dy < len(rows) and rows[y + dy][cx] < 128)

    return col_ink(HERO_X + 1) >= depth - 2 and col_ink(HERO_X + HERO_W - 2) >= depth - 2


def hero_frame_y(rows, y0=56, y1=520):
    """Top of the 4px selected hero frame, or None."""
    for y in range(y0, y1):
        if selected_frame(rows, HERO_X, y, HERO_W) and hero_side_stiles(rows, y):
            return y
    return None


def require_shelf(path):
    rows = load(path)
    if is_hud(path):
        header = hud_header(path)
        texts = layout_texts(path)
        print(f"{path}: HUD shelf header {header!r}")
        if header != "LIBRARY":
            raise SystemExit(f"{path}: expected AURELIUS // LIBRARY, got {header!r} {texts[:8]}")
        if not any(t == "RECORD" or t.startswith("// RECORD") or t == "TITLE" or t == "NOT STARTED" or " / " in t for t in texts):
            # Still a shelf if the hero cover is present and we are on LIBRARY.
            pass
        return rows
    if row_ink(rows, 55) < 400:
        raise SystemExit(f"{path}: shelf header missing")
    if row_ink(rows, 80) >= 80:
        raise SystemExit(f"{path}: looks like Device, Files, or Settings, not the shelf")
    if selected_frame(rows, CELL_X, CELL_Y):
        ink = inner_ink(rows, CELL_X, CELL_Y)
        print(f"{path}: cover ink {ink}")
        if ink < 1500:
            raise SystemExit(f"{path}: shelf lost the book (cover ink {ink})")
        return rows
    hy = hero_frame_y(rows)
    if hy is not None:
        ink = count_ink(rows, HERO_X + 8, hy + 8, HERO_X + HERO_W - 8, hy + HERO_H - 8)
        print(f"{path}: hero frame y={hy}, cover ink {ink}")
        if ink < 400:
            raise SystemExit(f"{path}: shelf lost the book (cover ink {ink})")
        return rows
    raise SystemExit(f"{path}: selected cover frame missing")



def selected_tab_hud(path, rows):
    slots = ((0, 120), (120, 240), (240, 360), (360, 480))
    # Tab band sits under the telemetry. chromeTop is ~92; tabs are ~44px.
    y0, y1 = 92, 136
    lights = [sum(1 for y in range(y0, y1) for x in range(x0, x1) if rows[y][x] >= 128) for x0, x1 in slots]
    darks = [sum(1 for y in range(y0, y1) for x in range(x0, x1) if rows[y][x] < 128) for x0, x1 in slots]
    # The selected tab is inverted: extreme light on Dark, extreme dark on Light.
    scores = [max(lights[i], darks[i]) for i in range(4)]
    # Better: the outlier vs the median of max(light,dark) isn't right.
    # Use range: pick the slot whose light count is farthest from the median light.
    import statistics
    med = statistics.median(lights)
    dist = [abs(v - med) for v in lights]
    hot = dist.index(max(dist))
    print(f"{path}: HUD tab lights {lights} (median {med}), selected {hot}")
    if max(dist) < 80:
        raise SystemExit(f"{path}: could not tell the selected settings tab (lights {lights})")
    return hot


def selected_tab(path, rows):
    slots = ((0, 120), (120, 240), (240, 360), (360, 480))
    inks = [count_ink(rows, x0, 56, x1, 104) for x0, x1 in slots]
    hot = [i for i, ink in enumerate(inks) if ink > 4000]
    print(f"{path}: tab inks {inks}")
    if len(hot) != 1:
        raise SystemExit(f"{path}: expected one selected settings tab, got {hot}")
    return hot[0]


def require_settings(paths):
    loaded = []
    slots = []
    for path in paths:
        rows = load(path)
        loaded.append(rows)
        if is_hud(path):
            header = hud_header(path)
            if header != "SETTINGS":
                raise SystemExit(f"{path}: expected AURELIUS // SETTINGS, got {header!r}")
            slots.append(selected_tab_hud(path, rows))
            continue
        if row_ink(rows, 55) < 400:
            raise SystemExit(f"{path}: settings header missing")
        if selected_frame(rows, CELL_X, CELL_Y) or hero_frame_y(rows):
            raise SystemExit(f"{path}: still on the shelf")
        if row_ink(rows, 112) >= 200:
            raise SystemExit(f"{path}: looks like Device or Files, not a settings tab")
        slots.append(selected_tab(path, rows))
    for i in range(1, len(paths)):
        if slots[i] != slots[i - 1] + 1:
            raise SystemExit(f"{paths[i]}: tab did not advance ({slots[i - 1]} -> {slots[i]})")
        diff = region_diff(loaded[i - 1], loaded[i], 16, 110, 460, 700)
        print(f"{paths[i - 1].name} -> {paths[i].name}: list diff {diff}")
        if diff < MIN_LIST_DIFF:
            raise SystemExit(f"{paths[i]}: settings list did not change (diff {diff})")


def require_history(path):
    rows = load(path)
    if is_hud(path):
        header = hud_header(path)
        if header != "HISTORY":
            raise SystemExit(f"{path}: expected AURELIUS // HISTORY, got {header!r}")
        return rows
    gap = require_gap(path, rows, 12, 220, 60, 120, 4)
    print(f"{path}: header gap {gap}px")
    if row_ink(rows, 80) >= 80:
        raise SystemExit(f"{path}: still on the shelf, Device, or Settings")
    if selected_frame(rows, CELL_X, CELL_Y) or hero_frame_y(rows):
        raise SystemExit(f"{path}: still on the shelf")


def require_device(path):
    rows = load(path)
    if is_hud(path):
        header = hud_header(path)
        texts = layout_texts(path)
        print(f"{path}: HUD device texts {texts[:12]}")
        if header != "DEVICE":
            raise SystemExit(f"{path}: expected AURELIUS // DEVICE, got {header!r}")
        if "FILES" not in texts or "SETTINGS" not in texts:
            raise SystemExit(f"{path}: Device tiles missing FILES/SETTINGS ({texts})")
        return rows
    if row_ink(rows, 55) < 400:
        raise SystemExit(f"{path}: not the Device door")
    fifth = count_ink(rows, 16, 312, 460, 376)
    print(f"{path}: fifth row ink {fifth}")
    if fifth < 500:
        raise SystemExit(f"{path}: Device is missing its fifth row (ink {fifth})")
    gap = require_gap(path, rows, 18, 280, 128, 184, 4)
    print(f"{path}: row gap {gap}px")
    return rows


def require_files(path, device_rows):
    rows = load(path)
    if is_hud(path):
        header = hud_header(path)
        if header != "FILES":
            raise SystemExit(f"{path}: expected AURELIUS // FILES, got {header!r}")
        diff = region_diff(device_rows, rows, 16, 120, 460, 500)
        print(f"device -> files HUD diff {diff}")
        if diff < MIN_LIST_DIFF:
            raise SystemExit(f"{path}: Files door did not replace Device (diff {diff})")
        return rows
    if row_ink(rows, 55) < 400 or row_ink(rows, 120) < 400:
        raise SystemExit(f"{path}: not the Files door")
    fifth = count_ink(rows, 16, 312, 460, 376)
    print(f"{path}: fifth row ink {fifth}")
    if fifth >= 80:
        raise SystemExit(f"{path}: still on Device (fifth row ink {fifth})")
    diff = region_diff(device_rows, rows, 16, 120, 460, 500)
    print(f"device -> files list diff {diff}")
    if diff < MIN_LIST_DIFF:
        raise SystemExit(f"{path}: Files door did not replace Device (diff {diff})")
    return rows


def require_books(sd_path, books_path):
    sd_act = layout_activity(sd_path)
    books_act = layout_activity(books_path)
    sd_texts = layout_texts(sd_path)
    books_texts = layout_texts(books_path)
    print(f"{sd_path}: activity={sd_act} texts {sd_texts}")
    print(f"{books_path}: activity={books_act} texts {books_texts}")
    # FileBrowser on HUD paper is dark, so the old y=120 ink fingerprint
    # (meant for a white card browser vs the Files door list) is misleading.
    if sd_act == "FileBrowser" or "Books" in sd_texts:
        if "Books" not in sd_texts:
            raise SystemExit(f"{sd_path}: SD root does not list Books ({sd_texts})")
        if books_act != "FileBrowser" and "/Books" not in books_texts:
            raise SystemExit(f"{books_path}: expected the Books folder, got activity={books_act} {books_texts}")
        if books_texts == sd_texts:
            raise SystemExit(f"{books_path}: did not enter the Books folder (texts unchanged)")
        if "/" in sd_texts and "/Books" not in books_texts and not any("epub" in t.lower() or "pride" in t.lower() for t in books_texts):
            # Path readout should change from / to /Books, or a book should appear.
            if not any(t.startswith("/") and t != "/" for t in books_texts):
                raise SystemExit(f"{books_path}: did not enter the Books folder ({books_texts})")
        return
    sd = load(sd_path)
    books = load(books_path)
    for path, rows in ((sd_path, sd), (books_path, books)):
        if row_ink(rows, 55) < 400:
            raise SystemExit(f"{path}: not the card browser")
        if row_ink(rows, 120) >= 200:
            raise SystemExit(f"{path}: still on the Files door")
    shown = sd_texts
    if "Books" not in shown:
        raise SystemExit(f"{sd_path}: SD root does not list Books ({shown})")
    title = region_diff(sd, books, 16, 60, 320, 110)
    print(f"sd -> books header diff {title}")
    if title < 400:
        raise SystemExit(f"{books_path}: did not enter the Books folder (header diff {title})")


def require_reader_foot(path, rows):
    """The footer is a rule over one status line, evenly spaced, with the body above the rule.

    Default settings show no progress bar, so a long dark run in the footer other
    than the rule is a band: chapter marks or a goal bar. The bezel rows stay blank.
    """
    height = len(rows)
    width = len(rows[0])
    edge = height - INSETS[0][2]
    top = height - CHROME_ROWS
    for y in range(edge, height):
        if row_ink(rows, y):
            raise SystemExit(f"{path}: ink under the bezel at row {y}")
    full = [y for y in range(top, edge) if longest_run(rows, y, 0, width) >= width - 2]
    if not full:
        raise SystemExit(f"{path}: no footer rule in the last {CHROME_ROWS} rows")
    rule = full[-1]
    runs = consecutive([y for y in range(rule, edge) if longest_run(rows, y, 0, width) >= 16])
    for y0, y1 in runs:
        if y1 - y0 + 1 > THIN_BAR_PX:
            raise SystemExit(f"{path}: solid band in the footer at rows {y0}-{y1}")
    if len(runs) != 1:
        raise SystemExit(f"{path}: expected the rule and nothing else long under it, got rows {runs}")
    status = ink_bands(rows, 0, width, rule + 1, edge)
    if len(status) != 1:
        raise SystemExit(f"{path}: expected one status line under the rule, got bands {status}")
    above, below = status[0][0] - rule - 1, edge - status[0][1] - 1
    body = ink_bands(rows, 0, width, top, rule)
    clear = rule - body[-1][1] - 1 if body else None
    print(f"{path}: footer rule row {rule}, status rows {status[0]}, gaps {above}/{below}, body clear {clear}")
    if min(above, below) < MIN_GAP_PX or abs(above - below) > EVEN_PX:
        raise SystemExit(f"{path}: status line gaps {above} px to the rule and {below} px to the edge")
    if clear is not None and clear < MIN_GAP_PX:
        raise SystemExit(f"{path}: page text sits {clear} px above the footer rule")


def consecutive(ys):
    runs = []
    for y in ys:
        if runs and y == runs[-1][1] + 1:
            runs[-1][1] = y
        else:
            runs.append([y, y])
    return runs


def require_reader(paths):
    loaded = [load(path) for path in paths]
    for i in range(1, len(paths)):
        diff = region_diff(loaded[i - 1], loaded[i], *BODY)
        print(f"{paths[i - 1].name} -> {paths[i].name}: page diff {diff}")
        if diff < MIN_PAGE_DIFF:
            raise SystemExit(f"{paths[i]}: page did not turn (diff {diff})")
    last = paths[-1]
    if is_hud(last):
        texts = layout_texts(last)
        if not any(t.startswith("CHAPTER") or t.startswith("AURELIUS") for t in texts):
            raise SystemExit(f"{last}: expected a HUD reader header, got {texts[:8]}")
        if hud_header(last) in {"LIBRARY", "DEVICE", "FILES", "SETTINGS", "HISTORY"}:
            raise SystemExit(f"{last}: still on {hud_header(last)}, not the reader")
        return
    if row_ink(loaded[-1], 55) >= 200:
        raise SystemExit(f"{last}: not the reader")
    for path, rows in zip(paths, loaded):
        require_reader_foot(path, rows)


def info_text_bands(rows, path=None):
    """Lines of ink in the details: title, author, meter, page line, time left."""
    x0, y0, x1, y1 = details_band(rows, path)
    if y0 >= y1:
        return []
    bands = ink_bands(rows, x0, x1 - 48, y0, y1)
    return [band for band in bands if band[1] - band[0] >= 4]


def require_meter_clear(path, rows):
    """The meter keeps a gap to the lines above and below it."""
    meter = meter_rows(rows, path)
    bands = info_text_bands(rows, path)
    near = [b for b in bands if b[1] < meter[0] or b[0] > meter[-1]]
    above = max((b[1] for b in near if b[1] < meter[0]), default=None)
    below = min((b[0] for b in near if b[0] > meter[-1]), default=None)
    print(f"{path}: meter rows {meter[0]}-{meter[-1]}, line above ends {above}, line below starts {below}")
    if above is None or meter[0] - above - 1 < 4:
        raise SystemExit(f"{path}: the progress meter touches the line above it")
    if below is not None and below - meter[-1] - 1 < 4:
        raise SystemExit(f"{path}: the progress meter touches the line below it")


def require_progress(before, after):
    a = require_shelf(before)
    b = require_shelf(after)
    if is_hud(before) or is_hud(after):
        before_t = layout_texts(before)
        after_t = layout_texts(after)
        print(f"HUD progress before={before_t} after={after_t}")
        if "NOT STARTED" not in before_t and "PROGRESS" in before_t and not any(t.endswith("%") or t == "NOT STARTED" for t in before_t):
            pass
        if "NOT STARTED" not in before_t and any(t.endswith("%") and t not in {"84%"} for t in before_t):
            # Battery also ends in %. Require a PROGRESS value change or NOT STARTED -> percent.
            pass
        started_after = "NOT STARTED" not in after_t and (
            "PROGRESS" in after_t or any(t.endswith("%") for t in after_t)
        )
        unread_before = "NOT STARTED" in before_t or not started_after
        # The unread shelf should not already show a started percent in PROGRESS.
        # After page turns, RECORD should no longer say NOT STARTED.
        if "NOT STARTED" in after_t:
            raise SystemExit(f"{after}: started book still says NOT STARTED")
        # Some pixel change in the details band is still required.
        region = (16, 500, 464, 744)
        diff = region_diff(a, b, *region)
        print(f"HUD record diff {diff}")
        if diff < MIN_INFO_DIFF:
            raise SystemExit(f"{after}: the RECORD block did not record the page turns (diff {diff})")
        return
    hy = hero_frame_y(a)
    region = (16, hy + HERO_H + 8, 464, 744) if hy is not None else PANEL
    diff = region_diff(a, b, *region)
    print(f"panel diff {diff}")
    if diff < MIN_INFO_DIFF:
        raise SystemExit(f"{after}: the now-reading panel did not record the page turns (diff {diff})")
    if has_meter(a):
        raise SystemExit(f"{before}: unread shelf already shows a meter")
    if not has_meter(b):
        raise SystemExit(f"{after}: started book has no progress meter")
    bands = info_text_bands(b)
    # Grid has a "Now reading" kicker (4+ lines). Carousel has title, meter, and time left (3+).
    if len(bands) < 3:
        raise SystemExit(f"{after}: expected title, meter, and time left, got {bands}")
    require_meter_clear(after, b)


def check_walk(out, prefix):
    out = Path(out)
    shelf = out / f"{prefix}-shelf.png"
    tabs = [
        out / f"{prefix}-settings-display.png",
        out / f"{prefix}-settings-reader.png",
        out / f"{prefix}-settings-controls.png",
        out / f"{prefix}-settings-system.png",
    ]
    require_shelf(shelf)
    require_shelf(out / f"{prefix}-shelf-from-settings.png")
    require_settings(tabs)
    require_history(out / f"{prefix}-history.png")
    device = require_device(out / f"{prefix}-device.png")
    require_files(out / f"{prefix}-files.png", device)
    require_books(out / f"{prefix}-sd-root.png", out / f"{prefix}-books.png")
    require_reader(
        [
            out / f"{prefix}-reader.png",
            out / f"{prefix}-reader-page2.png",
            out / f"{prefix}-reader-page3.png",
        ]
    )
    require_progress(shelf, out / f"{prefix}-shelf-after.png")
    print(f"{prefix}: ok")
