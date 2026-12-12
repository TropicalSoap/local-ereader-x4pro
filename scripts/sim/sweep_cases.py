"""Cases for scripts/sim/sweep.py.

Home, Settings, and every list render portrait whatever the reading
orientation, so they are swept in portrait. The reader and its overlays follow
`orientation` and are swept in all four. Taps are logical portrait points.
"""

import json
from datetime import datetime, timedelta, timezone

PORTRAIT = (480, 800)
LANDSCAPE = (800, 480)
SIZES = {0: PORTRAIT, 1: LANDSCAPE, 2: PORTRAIT, 3: LANDSCAPE}
FONT_SIZES = (12, 14, 16, 18)
TOOLBAR = 1
LIST_MENU = 0


class Case:
    def __init__(self, name, library, steps, settings=None, files=None, env=None):
        self.name = name
        self.library = library
        self.steps = steps
        self.settings = settings or {}
        self.files = files or {}
        self.env = env or {}


def shot(name, activity=None, text=(), absent=(), selection=False, size=None, same_as=None, framed=None,
         framed_at=None, bare_foot=False):
    """framed: how many 4px selection frames (a cover or the panel) must be visible; framed_at: the one frame's corner.
    bare_foot: the reader draws nothing over the bottom of the page."""
    expect = {"activity": activity, "text": text, "absent": absent, "selection": selection, "size": size}
    expect["same_as"] = same_as
    expect["framed"] = framed
    expect["framed_at"] = framed_at
    expect["bare_foot"] = bare_foot
    return ("shot", name, expect)


def swipe(x1, y1, x2, y2, settle=800):
    return [f"swipe {x1} {y1} {x2} {y2}", f"idle {settle}"]


def press(button, settle=400):
    return [f"press {button}", f"idle {settle}"]


def presses(button, count, settle=300):
    steps = []
    for _ in range(count):
        steps += press(button, settle)
    return steps


def tap(x, y, settle=400):
    return [f"tap {x} {y}", f"idle {settle}"]


START = ["idle 1500"]
HOME = {"activity": "Home", "text": ("Library",)}
SETTINGS_TAP = (360, 772)
FILES_TAP = (120, 772)
GOALS_TAP = (240, 772)
HISTORY_TAP = (40, 28)


def home_shot(name, selection=True):
    return shot(name, activity="Home", text=("Library",), selection=selection)


def library_cases():
    cases = []
    for library in ("empty", "sample", "grid", "long", "nocovers", "many"):
        steps = START + [home_shot(f"{library}-home", selection=library != "empty")]
        if library in ("grid", "long", "many", "nocovers"):
            steps += press("right") + [home_shot(f"{library}-right")]
            steps += press("down") + [home_shot(f"{library}-down")]
            steps += presses("down", 3) + [home_shot(f"{library}-down4")]
        if library == "many":
            steps += presses("down", 12) + [home_shot(f"{library}-end")]
        cases.append(Case(f"home-{library}", library, steps))
    return cases


def button_cases():
    """Every shelf action with buttons alone: Up past the first row, Down past the last."""
    steps = START + press("up") + [shot("buttons-header", activity="Home", text=("Library",), selection=True, framed=0)]
    steps += press("confirm") + [shot("buttons-history", activity="Home", text=("History",), selection=True)]
    steps += press("back") + [shot("buttons-header-back", activity="Home", selection=True, framed=0)]
    steps += press("down") + [shot("buttons-covers", activity="Home", selection=True, framed=1)]
    steps += presses("down", 4) + [shot("buttons-bar", activity="Home", selection=True, framed=0)]
    steps += press("right") + press("right") + press("confirm", 1000) + [shot("buttons-settings", activity="Settings", selection=True)]
    steps += press("back", 1000) + [shot("buttons-settings-back", activity="Home", selection=True, framed=0)]
    steps += press("left") + press("confirm", 1000) + [shot("buttons-goals", activity="Habits", selection=True)]
    steps += press("back", 1000) + [shot("buttons-goals-back", activity="Home", selection=True, framed=0)]
    steps += press("left") + press("confirm", 1000) + [shot("buttons-files", activity="FileBrowser", selection=True)]
    # Pin to the cover grid: framed counts are the 4px cell/panel frames, not the
    # carousel hero ring. Same pin as panel_cases and official 11-grid.
    return [Case("home-buttons", "grid", steps, settings=GRID_HOME)]


def reading_log(pages_by_age):
    """A reading log whose days sit at the given ages (0 = today, by the sim's UTC clock)."""
    today = datetime.now(timezone.utc).date()
    days = [{"ymd": int((today - timedelta(days=age)).strftime("%Y%m%d")), "pages": n} for age, n in pages_by_age]
    return json.dumps({"days": days, "goals": []})


PANEL_TAP = (240, 628)
# Top-left corners of the selection frame: the first cover, the first cover of the grid's last visible row, the panel.
CELL = (12, 64)
LAST_ROW_CELL = (12, 293)
PANEL = (12, 522)
# Five reading days in the last week: enough history for a pace.
HISTORY = {".crosspoint/reading_log.json": reading_log([(0, 25), (1, 25), (3, 25), (4, 25), (6, 25)])}
GRID_HOME = {"homeLayout": 1}


def panel_cases():
    """The now-reading panel: empty, with a pace, without one, long titles, a TXT book; buttons and touch."""
    read = START + press("confirm", 1500) + presses("right", 3, 800) + [shot("reader", activity="EpubReader")]
    read += press("back", 1500)
    cases = []
    steps = START + [home_shot("empty", selection=True)] + [shot("empty-text", text=("Nothing open yet",))]
    steps += presses("down", 4) + [shot("empty-skips", activity="Home", text=("Browse Files",), selection=True, framed=0)]
    cases.append(Case("panel-empty", "grid", steps, settings=GRID_HOME))

    # The first cover is the book just read; four Downs walk the twelve-book grid to the panel.
    steps = read + [shot("home", activity="Home", text=("Now reading", "Frankenstein", "at your pace"), framed_at=CELL)]
    steps += presses("down", 4) + [shot("focus", activity="Home", text=("Now reading",), framed_at=PANEL)]
    steps += press("up") + [shot("up", activity="Home", framed_at=LAST_ROW_CELL)]
    steps += press("down") + press("down") + [shot("bar", activity="Home", selection=True, framed=0)]
    steps += press("up") + [shot("bar-up", activity="Home", framed_at=PANEL)]
    steps += press("back") + [shot("back", activity="Home", framed_at=LAST_ROW_CELL)]
    steps += press("down") + press("confirm", 1500) + [shot("open", activity="EpubReader", same_as="reader")]
    cases.append(Case("panel-buttons", "grid", steps, settings=GRID_HOME, files=HISTORY))

    steps = read + tap(*PANEL_TAP, 1500) + [shot("tap", activity="EpubReader", same_as="reader")]
    cases.append(Case("panel-tap", "grid", steps, settings=GRID_HOME, files=HISTORY))

    # Three page turns today are one reading day: not enough history, so pages left.
    steps = read + [shot("fallback", activity="Home", text=("Now reading", "pages left"), framed_at=CELL)]
    cases.append(Case("panel-no-history", "grid", steps, settings=GRID_HOME))

    steps = read + [shot("long", activity="Home", text=("Now reading", "at your pace"), framed_at=CELL)]
    cases.append(Case("panel-long", "long", steps, settings=GRID_HOME, files=HISTORY))

    steps = START + press("confirm", 1500) + presses("right", 2, 800) + press("back", 1500)
    steps += [shot("txt", activity="Home", text=("Now reading", "Page 3 of", "pages left"), framed_at=CELL)]
    cases.append(Case("panel-txt", "empty", steps, settings=GRID_HOME, files={"Books/A Plain Text Book.txt": TXT_BOOK}))
    return cases


def race_cases():
    """Moves and Confirm that land while a 400 ms panel refresh is still running."""
    env = {"AURELIUS_SIM_REFRESH_MS": "400"}
    steps = START + ["press right", "press right", "press right", "idle 3000"]
    steps += [shot("race-moves", activity="Home", selection=True, framed=1)]
    steps += ["press right", "press right", "press confirm", "idle 3000", shot("race-confirm", activity="EpubReader")]
    return [Case("home-race", "grid", steps, settings=GRID_HOME, env=env)]


DEVICE_ROWS = [
    ("files", "Home", "Recent"),
    ("goals", "Habits", "Goals"),
    ("catalog", "Library", "Recent"),
    ("transfer", "NetworkModeSelection", "TRANSFER"),
    ("settings", "Settings", "Display"),
]
FILE_ROWS = [("recent", "RecentBooks", None), ("sd", "FileBrowser", "Books"), ("screens", "FileBrowser", None)]


def door_cases():
    steps = START + tap(*HISTORY_TAP) + [shot("history", activity="Home", text=("History",), selection=True)]
    steps += press("down") + [shot("history-down", activity="Home", text=("History",), selection=True)]
    steps += press("up") + press("confirm") + [shot("device", activity="Home", text=("Device",), selection=True)]
    # 2x3 Device grid: Right from Files to Goals, Down from Files to Catalog,
    # Right from Catalog to Transfer, Down from Transfer to Settings.
    device_steps = {
        "goals": ["right"],
        "catalog": ["left", "down"],
        "transfer": ["right"],
        "settings": ["down"],
    }
    for row, (name, activity, marker) in enumerate(DEVICE_ROWS):
        steps += press("confirm", 800) + [shot(f"device-{name}", activity=activity, text=(marker,) if marker else ())]
        steps += press("back", 800) + [shot(f"device-{name}-back", activity="Home", text=("Device",), selection=True)]
        if name == "settings":
            break
        for key in device_steps[DEVICE_ROWS[row + 1][0]]:
            steps += press(key)
    steps += press("back") + [shot("device-back", activity="Home", text=("History",), selection=True)]
    steps += press("back") + [home_shot("history-back")]
    cases = [Case("doors-device", "grid", steps)]
    steps = START + tap(*HISTORY_TAP) + press("confirm") + press("confirm") + [
        shot("files", activity="Home", text=("Recent",), selection=True)
    ]
    for row, (name, activity, marker) in enumerate(FILE_ROWS):
        steps += press("confirm", 800) + [shot(f"files-{name}", activity=activity, text=(marker,) if marker else ())]
        steps += press("back", 800) + [shot(f"files-{name}-back", activity="Home", text=("Recent",), selection=True)]
        steps += press("down")
    cases.append(Case("doors-files", "grid", steps))
    # Files lists the crash report only when the card has one.
    steps = START + tap(*HISTORY_TAP) + press("confirm") + press("confirm") + presses("down", 3)
    steps += [shot("files-crash", activity="Home", text=("crash_report.txt",), selection=True)]
    steps += press("confirm", 1500) + [shot("files-crash-open", activity="TxtReader")]
    cases.append(Case("doors-crash", "grid", steps, files={"crash_report.txt": "Reset reason: test\n"}))
    steps = START + presses("right", 4) + [home_shot("moved")]
    steps += tap(*FILES_TAP) + [shot("browse", activity="FileBrowser", selection=True)]
    steps += press("confirm") + [shot("browse-books", activity="FileBrowser", selection=True)]
    steps += press("back", 600) + press("back", 800)
    steps += [shot("browse-back", activity="Home", text=("Library",), selection=True, same_as="moved")]
    steps += tap(*SETTINGS_TAP) + press("back", 800)
    steps += [shot("settings-back", activity="Home", text=("Library",), selection=True, same_as="moved")]
    steps += tap(*HISTORY_TAP) + press("confirm") + press("back") + press("back")
    steps += [shot("doors-back", activity="Home", text=("Library",), selection=True, same_as="moved")]
    cases.append(Case("doors-bar", "grid", steps))
    return cases


SETTINGS_TABS = [("display", 9), ("reader", 7), ("controls", 9), ("system", 12)]
# Rows that open a message with nothing to choose: Check for updates says official updates are off.
INFO_ROWS = {("system", 10)}
# Rows whose Confirm does not open a sub-screen. Back then leaves Settings.
SETTINGS_BACK_HOME = {
    ("display", 1),
    ("display", 3),
    ("display", 7),
    ("display", 8),
        ("reader", 1),
    ("reader", 4),
    ("reader", 5),
            ("controls", 2),
    ("controls", 7),
        ("system", 1),
    ("system", 2),
    ("system", 3),
    ("system", 4),
    ("system", 5),
                ("system", 10),
}


def settings_cases():
    """Every row of every tab: focused, opened, and closed again with Back."""
    cases = []
    steps = START + tap(*SETTINGS_TAP) + press("up")
    for index, (tab, rows) in enumerate(SETTINGS_TABS):
        steps += [shot(f"{tab}", activity="Settings", selection=True)]
        for row in range(rows):
            steps += press("down", 300) + [shot(f"{tab}-row{row}", activity="Settings", selection=True)]
        # Back now leaves Settings (it opens on a row). Up returns to the tab bar,
        # then Confirm still steps Display, Reader, Controls, System.
        steps += presses("up", rows) + press("confirm")
    steps += press("back", 800) + [home_shot("settings-home")]
    cases.append(Case("settings-tabs", "grid", steps))
    for index, (tab, rows) in enumerate(SETTINGS_TABS):
        for row in range(rows):
            name = f"settings-{tab}-{row}"
            steps = START + tap(*SETTINGS_TAP) + press("up") + presses("confirm", index) + presses("down", row + 1)
            steps += press("confirm", 1000) + [shot(f"{name}-open", selection=(tab, row) not in INFO_ROWS)]
            back_activity = "Home" if (tab, row) in SETTINGS_BACK_HOME else "Settings"
            steps += press("back", 1000) + [shot(f"{name}-back", activity=back_activity, selection=True)]
            cases.append(Case(name, "sample", steps))
    # The one destructive row, carried through: Clear, the result, and Back.
    steps = START + tap(*SETTINGS_TAP) + press("up") + presses("confirm", 3) + presses("down", 10)
    steps += press("confirm", 1000) + press("down") + [shot("clear-focused", activity="ClearCache", selection=True)]
    steps += press("confirm", 1500) + [shot("clear-done", activity="ClearCache", text=("Cache Cleared",))]
    steps += press("back", 1000) + [shot("clear-back", activity="Settings", selection=True)]
    cases.append(Case("settings-clear-cache", "sample", steps))
    return cases


def reader_steps(prefix, size, menu, orientation=0):
    # Touch boards flip the front buttons in inverted and landscape CCW.
    forward = "left" if orientation in (2, 3) else "right"
    steps = START + press("confirm", 1500) + [shot(f"{prefix}-p1", activity="EpubReader", size=size)]
    steps += press(forward, 800) + [shot(f"{prefix}-p2", activity="EpubReader", size=size)]
    steps += press(forward, 800) + [shot(f"{prefix}-p3", activity="EpubReader", size=size)]
    if menu == TOOLBAR:
        steps += press("confirm", 800) + [shot(f"{prefix}-toolbar", activity="EpubReader", size=size, selection=True)]
        steps += press("right") + [shot(f"{prefix}-toolbar-cursor", activity="EpubReader", size=size, selection=True)]
        steps += press("confirm", 800) + [shot(f"{prefix}-panel", activity="EpubReader", size=size, selection=False)]
        steps += press("down") + [shot(f"{prefix}-panel-row", activity="EpubReader", size=size, selection=True)]
        steps += press("back", 600) + press("back", 600)
    else:
        steps += press("confirm", 800) + [shot(f"{prefix}-menu", activity="EpubReaderMenu", selection=True)]
        steps += presses("down", 6) + [shot(f"{prefix}-menu-down", activity="EpubReaderMenu", selection=True)]
        steps += press("back", 800)
    steps += [shot(f"{prefix}-after", activity="EpubReader", size=size)]
    steps += press("back", 1200) + [home_shot(f"{prefix}-home")]
    return steps


def reader_cases():
    cases = []
    for orientation, size in SIZES.items():
        for font in FONT_SIZES:
            name = f"reader-o{orientation}-f{font}"
            settings = {"orientation": orientation, "fontSize": font, "readerMenuStyle": TOOLBAR}
            cases.append(Case(name, "sample", reader_steps(name, size, TOOLBAR, orientation), settings))
    for spacing in range(4):
        for font in (12, 18):
            name = f"reader-spacing{spacing}-f{font}"
            settings = {"lineSpacing": spacing, "fontSize": font, "readerMenuStyle": TOOLBAR}
            cases.append(Case(name, "sample", reader_steps(name, PORTRAIT, TOOLBAR), settings))
    for orientation, size in SIZES.items():
        name = f"reader-menu-o{orientation}"
        settings = {"orientation": orientation, "readerMenuStyle": LIST_MENU}
        cases.append(Case(name, "sample", reader_steps(name, size, LIST_MENU, orientation), settings))
    for orientation, size in SIZES.items():
        name = f"reader-long-o{orientation}"
        settings = {"orientation": orientation, "fontSize": 18, "readerMenuStyle": TOOLBAR}
        cases.append(Case(name, "long", reader_steps(name, size, TOOLBAR, orientation), settings))
    return cases


TXT_BOOK = "\n\n".join(
    f"Paragraph {i}. " + "The quick brown fox jumps over the lazy dog. " * 12 for i in range(60)
)


def txt_cases():
    """The plain-text reader shares the reader chrome: every orientation and font size."""
    cases = []
    for orientation, size in SIZES.items():
        forward = "left" if orientation in (2, 3) else "right"
        for font in FONT_SIZES:
            name = f"txt-o{orientation}-f{font}"
            steps = START + press("confirm", 1500) + [shot(f"{name}-p1", activity="TxtReader", size=size)]
            steps += press(forward, 800) + [shot(f"{name}-p2", activity="TxtReader", size=size)]
            steps += press(forward, 800) + [shot(f"{name}-p3", activity="TxtReader", size=size)]
            steps += press("back", 1200) + [home_shot(f"{name}-home")]
            settings = {"orientation": orientation, "fontSize": font}
            cases.append(Case(name, "empty", steps, settings, files={"Books/A Plain Text Book.txt": TXT_BOOK}))
    return cases


def page_steps(prefix, activity, size, orientation=0, bare_foot=False):
    forward = "left" if orientation in (2, 3) else "right"
    page = {"activity": activity, "size": size, "bare_foot": bare_foot}
    steps = START + press("confirm", 1500) + [shot(f"{prefix}-p1", **page)]
    steps += press(forward, 800) + [shot(f"{prefix}-p2", **page)]
    steps += presses(forward, 3, 800) + [shot(f"{prefix}-p5", **page)]
    steps += press("back", 1200) + [home_shot(f"{prefix}-home")]
    return steps


TXT_FILES = {"Books/A Plain Text Book.txt": TXT_BOOK}
XTC_BOTTOM = 1
XTC_TOP = 2
BOOK_BAR = 0
CHAPTER_BAR = 1


def xtc_cases():
    """XTC pins portrait. Its status line can be hidden, leaving the page's own footer, at the bottom, or at the top."""
    cases = []
    for library in ("xtc", "xtc-plain"):
        for mode, label in ((0, "hide"), (XTC_BOTTOM, "bottom"), (XTC_TOP, "top")):
            name = f"{library}-{label}"
            steps = page_steps(name, "XtcReader", PORTRAIT, bare_foot=mode == 0)
            cases.append(Case(name, library, steps, {"xtcStatusBarMode": mode}))
    settings = {"xtcStatusBarMode": XTC_BOTTOM, "statusBarProgressBar": BOOK_BAR, "statusBarProgressBarThickness": 2}
    cases.append(Case("xtc-bottom-bar", "xtc", page_steps("xtc-bottom-bar", "XtcReader", PORTRAIT), settings))
    settings = {"xtcStatusBarMode": XTC_BOTTOM, "orientation": 1}
    cases.append(Case("xtc-o1", "xtc", page_steps("xtc-o1", "XtcReader", PORTRAIT), settings))
    return cases


def night_cases():
    """Night mode inverts the panel output only; the reader draws the same footer."""
    cases = []
    for orientation, size in SIZES.items():
        settings = {"orientation": orientation, "fontSize": 16, "screenInverted": 1}
        name = f"night-epub-o{orientation}"
        cases.append(Case(name, "sample", page_steps(name, "EpubReader", size, orientation), settings))
        name = f"night-txt-o{orientation}"
        steps = page_steps(name, "TxtReader", size, orientation)
        cases.append(Case(name, "empty", steps, settings, files=TXT_FILES))
    settings = {"xtcStatusBarMode": XTC_BOTTOM, "screenInverted": 1}
    cases.append(Case("night-xtc", "xtc", page_steps("night-xtc", "XtcReader", PORTRAIT), settings))
    return cases


def footer_cases():
    """The opt-in progress bar at every thickness, the folio alone, and a book title in the status line."""
    cases = []
    bars = [(BOOK_BAR, t, o) for t in range(3) for o in (0, 2)]
    bars += [(CHAPTER_BAR, 1, 0), (BOOK_BAR, 2, 1), (BOOK_BAR, 2, 3)]
    for mode, thickness, orientation in bars:
        settings = {"orientation": orientation, "statusBarProgressBar": mode}
        settings["statusBarProgressBarThickness"] = thickness
        kind = "book" if mode == BOOK_BAR else "chapter"
        name = f"bar-{kind}-t{thickness}-o{orientation}"
        cases.append(Case(name, "sample", page_steps(name, "EpubReader", SIZES[orientation], orientation), settings))
    settings = {"statusBarProgressBar": CHAPTER_BAR, "statusBarProgressBarThickness": 2, "screenInverted": 1}
    steps = page_steps("bar-txt-night", "TxtReader", PORTRAIT)
    cases.append(Case("bar-txt-night", "empty", steps, settings, TXT_FILES))
    folio = {"statusBarChapterPageCount": 0, "statusBarBookProgressPercentage": 0, "statusBarBattery": 0}
    for orientation in (0, 2):
        name = f"folio-o{orientation}"
        settings = dict(folio, orientation=orientation)
        cases.append(Case(name, "sample", page_steps(name, "EpubReader", SIZES[orientation], orientation), settings))
    cases.append(Case("title-o0", "long", page_steps("title-o0", "EpubReader", PORTRAIT), {"statusBarTitle": 0}))
    return cases



def carousel_cases():
    """Swipe, fling, Goals button, and hold-to-scroll on the default carousel."""
    steps = START + [shot("home", activity="Home", text=("Library", "GOALS", "BROWSE FILES", "SETTINGS"), selection=True)]
    steps += swipe(300, 400, 180, 400) + [shot("swipe", activity="Home", text=("Library", "GOALS"), selection=True)]
    steps += tap(*GOALS_TAP, 800) + [shot("goals", activity="Habits", text=("GOALS",), selection=True)]
    steps += press("back", 800) + [shot("goals-back", activity="Home", text=("GOALS",), selection=True)]
    steps += tap(*SETTINGS_TAP, 800) + [shot("settings", activity="Settings", selection=True)]
    steps += press("back", 800) + tap(*FILES_TAP, 800) + [shot("files", activity="FileBrowser", selection=True)]
    return [Case("home-carousel-swipe", "grid", steps)]


CASES = (
    library_cases()
    + button_cases()
    + carousel_cases()
    + panel_cases()
    + race_cases()
    + door_cases()
    + settings_cases()
    + reader_cases()
    + txt_cases()
    + xtc_cases()
    + night_cases()
    + footer_cases()
)
