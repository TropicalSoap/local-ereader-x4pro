#!/usr/bin/env python3
"""Fail when text or an element collides with, or is clipped by, another one.

Reads the `<frame>.layout.json` the simulator writes next to every logical
screenshot. Each element is one outermost GfxRenderer call in draw order; text
carries the ink box of every glyph. Only what is visible counts: a glyph part
outside its clip rect is reported once as clipped, and an overlap hidden under
an opaque fill drawn later is not a collision.

  text-clipped    a glyph is cut by the screen edge or the active clip rect
  text-flush-edge a long title runs to the screen edge with no ellipsis
  text-text       glyphs of two text runs overlap where both are visible
  text-line       a glyph crosses a line, a stroke edge, or an image
  text-fill       a glyph has no contrast with the fill under it, or crosses
                  that fill's edge onto a different background
  text-covered    a fill drawn later hides part of the text
  image-clipped   an image is cut by the screen edge or the clip rect.
                  Home's carousel lets a neighbor cover hang off the left or
                  right edge; that cut is allowed.
  image-covered   a fill drawn later hides part of an image
  image-image     two images partly overlap
  battery-twice   a frame shows more than one battery level: two battery icons,
                  or an icon plus a "BAT 87%" readout. One per page.
  header-label    an Aurelius HUD frame for a known activity has the wrong
                  "AURELIUS // NAME" header (the goal-date screen must not say
                  LIBRARY, pick-a-book must not say SETTINGS).

Reader pages (EPUB, TXT, XTC) also have their footer checked, bottom rows only:

  reader-band     a bar in the footer is more than 6 px tall where the bezel
                  leaves it visible: a progress bar is thin
  reader-fill     the footer holds more than one bar, or its bar does not start
                  at the left edge, or its length is not the progress the
                  status line shows (the book percent or the chapter's pages)
  reader-status   the status line has no rule above it, or the gap between the
                  rule and the status ink differs from the gap between the ink
                  and the viewable edge (or a bar under it), or either is
                  under 4 px. XTC can show the status line at the top; there
                  the rule is under it.

An overlay (drawn inside LAYOUT_PROBE_OVERLAY, such as a popup or the reader
toolbar) and a framed panel (an opaque fill with a contrasting fill or stroke
just inside its edge) may cover what was drawn before them; their own content
is still checked.

Usage: layoutcheck.py FRAME.layout.json|DIR [...]
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
READERS = {"EpubReader", "TxtReader", "XtcReader"}
# Rows at each end of a reader page that hold its status line, rule, and bar.
CHROME_ROWS = 72
THIN_BAR_PX = 6
MIN_GAP_PX = 4
EVEN_PX = 2
STATUS_INK = re.compile(r"^[\d/%:~\s]+$")
PROGRESS = re.compile(r"^(?:(\d+)/(\d+))?\s*(?:(\d+)%)?$")
BATTERY_READOUT = re.compile(r"\bBAT \d+%")
HUD_TITLE = re.compile(r"AURELIUS|^CHAPTER\b")


def font_id(name):
    found = re.search(rf"#define {name} \((-?\d+)\)", (ROOT / "src" / "fontIds.h").read_text())
    return int(found.group(1))


def oriented_insets():
    """Bezel insets (top, right, bottom, left) per orientation, as GfxRenderer::getOrientedViewableTRBL turns them."""
    board = (ROOT / "sim" / "compat" / "include" / "BoardConfig.h").read_text()
    block = re.search(r"struct ViewableInsets \{(.*?)\};", board, re.S).group(1)
    v = {k: int(n) for k, n in re.findall(r"int (\w+) = (\d+);", block)}
    t, r, b, l = v["top"], v["right"], v["bottom"], v["left"]
    return {0: (t, r, b, l), 1: (l, t, r, b), 2: (b, l, t, r), 3: (r, b, l, t)}


STATUS_FONT = font_id("SMALL_FONT_ID")
HUD_FONTS = {font_id(n) for n in ("HUD_10_FONT_ID", "HUD_12_FONT_ID", "HUD_16_FONT_ID")}
INSETS = oriented_insets()


def area(a):
    return max(0, a[2] - a[0]) * max(0, a[3] - a[1])


def inter(a, b):
    return (max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3]))


def overlaps(a, b):
    return area(inter(a, b)) > 0


def contains(outer, inner):
    return inner[0] >= outer[0] and inner[1] >= outer[1] and inner[2] <= outer[2] and inner[3] <= outer[3]


def rect(e):
    return (e["x"], e["y"], e["x"] + e["w"], e["y"] + e["h"])


def stroke_edges(e):
    x0, y0, x1, y1 = rect(e)
    lw = max(1, e.get("lw", 1))
    return [
        (x0, y0, x1, min(y1, y0 + lw)),
        (x0, max(y0, y1 - lw), x1, y1),
        (x0, y0, min(x1, x0 + lw), y1),
        (max(x0, x1 - lw), y0, x1, y1),
    ]


def label(e):
    if e["kind"] == "text":
        return f'text "{e["text"][:40]}"'
    return f'{e["color"]} {e["kind"]} {rect(e)}'


def contrasting(a, b):
    return {a, b} == {"black", "white"} or "mixed" in (a, b) or "gray" in (a, b)


def subtract(box, cut):
    """Parts of box outside cut, as up to four boxes."""
    if not overlaps(box, cut):
        return [box]
    x0, y0, x1, y1 = box
    cx0, cy0, cx1, cy1 = inter(box, cut)
    parts = [(x0, y0, x1, cy0), (x0, cy1, x1, y1), (x0, cy0, cx0, cy1), (cx1, cy0, x1, cy1)]
    return [p for p in parts if area(p)]


def remaining(box, cuts):
    left = [box]
    for cut in cuts:
        left = [part for piece in left for part in subtract(piece, cut)]
        if not left:
            break
    return left


class Frame:
    def __init__(self, path):
        data = json.loads(Path(path).read_text())
        self.path = Path(path)
        self.screen = (0, 0, data["width"], data["height"])
        self.activity = data.get("activity", "")
        self.orientation = data.get("frameOrientation", data.get("orientation", 0))
        self.elements = data["elements"]
        # Battery icons the draw code marked; the same icon repainted (a gray pass) counts once.
        self.batteries = sorted({tuple(b) for b in data.get("batteries", [])})
        self.fills = [e for e in self.elements if e["kind"] == "fill"]
        self.panels = self.find_panels()
        self.problems = []

    def view(self, e):
        return inter(tuple(e["clip"]), self.screen)

    def hangs_off_side(self, box):
        """A carousel peek: the box hangs off the left or right screen edge only."""
        x0, y0, x1, y1 = box
        sl, st, sr, sb = self.screen
        off_left = sl - x0
        off_right = x1 - sr
        return (off_left > 16 and off_right <= 0) or (off_right > 16 and off_left <= 0)

    def painted(self, e):
        return inter(rect(e), self.view(e))

    def later_fills(self, e):
        return [self.painted(f) for f in self.fills if f["seq"] > e["seq"]]

    def glyphs(self, t):
        """Visible parts of each glyph: inside the clip, not under a fill drawn later."""
        v = self.view(t)
        cuts = self.later_fills(t)
        return [part for g in t["glyphs"] if overlaps(g, v) for part in remaining(inter(g, v), cuts)]

    def find_panels(self):
        panels = {f["seq"] for f in self.fills if f.get("overlay") or self.is_panel(f)}
        for f in self.fills:
            for p in list(panels):
                if p < f["seq"] <= p + 3:
                    host = next(h for h in self.fills if h["seq"] == p)
                    if contains(self.painted(host), self.painted(f)):
                        panels.add(f["seq"])
        return panels

    def is_panel(self, f):
        outer = self.painted(f)
        if area(outer) == 0:
            return False
        for e in self.elements:
            if e["seq"] <= f["seq"] or e["seq"] > f["seq"] + 3 or e["kind"] not in ("fill", "stroke"):
                continue
            inner = self.painted(e)
            margin = (inner[0] - outer[0], inner[1] - outer[1], outer[2] - inner[2], outer[3] - inner[3])
            if all(0 <= m <= 4 for m in margin) and contrasting(e["color"], f["color"]):
                return True
        return False

    def hidden(self, region, after, before=None):
        for f in self.fills:
            if f["seq"] <= after or (before is not None and f["seq"] >= before):
                continue
            if contains(self.painted(f), region):
                return True
        return False

    def report(self, rule, message):
        self.problems.append(f"{rule}: {message}")

    def check(self):
        texts = [e for e in self.elements if e["kind"] == "text"]
        others = [e for e in self.elements if e["kind"] != "text"]
        for t in texts:
            self.check_text_clip(t)
        for i, a in enumerate(texts):
            for b in texts[i + 1 :]:
                if overlaps(rect(a), rect(b)):
                    self.check_text_text(a, b)
        for t in texts:
            box = self.painted(t)
            for o in others:
                if not overlaps(box, self.painted(o)):
                    continue
                if o["kind"] == "fill":
                    self.check_text_covered(t, o)
                else:
                    self.check_text_shape(t, o)
            self.check_text_background(t)
        images = [e for e in others if e["kind"] == "image"]
        for img in images:
            self.check_image(img)
        for i, a in enumerate(images):
            for b in images[i + 1 :]:
                ra, rb = self.painted(a), self.painted(b)
                if overlaps(ra, rb) and not contains(ra, rb) and not contains(rb, ra):
                    region = inter(ra, rb)
                    if not self.hidden(region, min(a["seq"], b["seq"]), max(a["seq"], b["seq"])):
                        self.report("image-image", f"{label(a)} and {label(b)} overlap")
        self.check_text_flush()
        self.check_battery(texts)
        self.check_header_label(texts)
        if self.activity in READERS and not self.aurelius_hud():
            self.check_reader_chrome()
        return self.problems

    def check_battery(self, texts):
        readouts = [t["text"] for t in texts if BATTERY_READOUT.search(t.get("text", ""))]
        shown = len(self.batteries) + len(readouts)
        if shown > 1:
            where = [f"icon at {b[0]},{b[1]}" for b in self.batteries] + [f"text {r!r}" for r in readouts]
            self.report("battery-twice", f"{shown} battery indicators on one page: {', '.join(where)}")

    # Screens that used to inherit a parent section's header (Library, Settings)
    # must keep the name of this screen itself.
    HUD_HEADERS = {
        "GoalDate": "AURELIUS // FINISH DATE",
        "PickGoalBook": "AURELIUS // PICK A BOOK",
        "Habits": "AURELIUS // GOALS",
    }

    def check_header_label(self, texts):
        if not self.aurelius_hud():
            return
        want = self.HUD_HEADERS.get(self.activity)
        if not want:
            return
        shown = [t.get("text", "") for t in texts]
        if want not in shown:
            self.report("header-label", f"header should read {want!r}, got {shown[:8]}")

    def page_paper(self, text_color=None):
        """Paper behind a glyph when no earlier fill covers it.

        A near-full fill wins. Overlay fills (toolbar sheets, dialogs) are
        not the page. Otherwise a white page, except white HUD ink
        (Dark style) implies black paper because Home clears the framebuffer
        without logging a fill.
        """
        width, height = self.screen[2], self.screen[3]
        for f in self.fills:
            if f.get("overlay"):
                continue
            box = self.painted(f)
            if box[2] - box[0] >= width * 0.9 and box[3] - box[1] >= height * 0.5:
                return f["color"]
        if text_color == "white":
            return "black"
        return "white"

    def aurelius_hud(self):
        """True when this frame used the Aurelius HUD fonts or labels."""
        for e in self.elements:
            if e["kind"] != "text":
                continue
            if HUD_TITLE.search(e["text"] or "") or e.get("font") in HUD_FONTS:
                return True
        return False

    def check_text_flush(self):
        # A title that runs to the screen edge without an ellipsis looks clipped
        # even when every glyph is fully inside the clip rect (the reader title
        # bug that first slipped through). Right-aligned values ending in a
        # digit or % are allowed; so is a lone mark or punctuation.
        sl, st, sr, sb = self.screen
        for t in self.elements:
            if t["kind"] != "text":
                continue
            s = (t.get("text") or "").strip()
            if not s or s.endswith("...") or s.endswith("…"):
                continue
            if not s[-1].isalpha():
                continue
            if len(s) < 8:
                continue
            if self.activity == "Home" and self.hangs_off_side(rect(t)):
                continue
            box = self.shown(t)
            if not box:
                continue
            if box[2] >= sr - 2 or box[0] <= sl + 2:
                self.report(
                    "text-flush-edge",
                    f"{label(t)} {s!r} runs to the screen edge without an ellipsis",
                )

    def shown(self, e):
        """The visible part of a page element as one box, or None when an overlay or a later fill hides it all."""
        if e.get("overlay"):
            return None
        parts = remaining(self.painted(e), self.later_fills(e))
        if not parts:
            return None
        return (min(p[0] for p in parts), min(p[1] for p in parts), max(p[2] for p in parts), max(p[3] for p in parts))

    def check_reader_chrome(self):
        width, height = self.screen[2], self.screen[3]
        top, right, bottom, left = INSETS.get(self.orientation, INSETS[0])
        view = (left, top, width - right, height - bottom)
        rules = [self.painted(e) for e in self.elements if e["kind"] == "line" and not e.get("overlay")]
        rules = [r for r in rules if r[3] - r[1] == 1 and r[2] - r[0] >= width * 0.9]
        for zone, foot in (((0, height - CHROME_ROWS, width, height), True), ((0, 0, width, CHROME_ROWS), False)):
            fills = []
            for f in self.fills:
                box = self.shown(f)
                if f["color"] == "black" and box and overlaps(box, zone):
                    fills.append((f, box))
            status = []
            for t in self.elements:
                box = self.shown(t) if t["kind"] == "text" else None
                if box and t.get("font") == STATUS_FONT and contains(zone, box):
                    status.append((t, box))
            ink = [g for t, _ in status if STATUS_INK.match(t["text"]) for g in self.glyphs(t)]
            rows = (min(g[1] for g in ink), max(g[3] for g in ink)) if ink else None
            for f, box in fills:
                seen = inter(box, view)
                if box[2] - box[0] >= 16 and seen[3] - seen[1] > THIN_BAR_PX:
                    self.report("reader-band", f"{label(f)} is a {seen[3] - seen[1]} px band where it can be seen")
            # The battery's level marks sit in the status line's rows; any other fill is a bar, however short.
            bars = [(f, box) for f, box in fills if not rows or box[1] >= rows[1] or box[3] <= rows[0]]
            self.check_reader_bars(bars, status, view)
            if rows:
                self.check_reader_status(rows, [r for r in rules if overlaps(r, zone)], bars, view, foot)

    def check_reader_bars(self, bars, status, view):
        if not bars:
            return
        if len(bars) > 1:
            shown = ", ".join(str(box) for _, box in bars)
            self.report("reader-fill", f"{len(bars)} bars in the footer, one progress bar at most: {shown}")
            return
        f, box = bars[0]
        if box[0] > view[0] + 1:
            self.report("reader-fill", f"{label(f)} does not start at the left edge")
            return
        middle = (view[0] + view[2]) / 2
        right = [(t, b) for t, b in status if PROGRESS.match(t["text"].strip()) and (b[0] + b[2]) / 2 > middle]
        if not right:
            self.report("reader-fill", f"{label(f)} has no progress text in the status line to match")
            return
        text = max(right, key=lambda tb: tb[1][0])[0]["text"].strip()
        page, pages, percent = PROGRESS.match(text).groups()
        wanted = []
        if percent:
            wanted.append(int(percent) / 100)
        if pages and int(pages) > 0:
            wanted.append(int(page) / int(pages))
        length = box[2] - box[0]
        tracks = (self.screen[2], view[2] - view[0])
        if not any(abs(length - track * w) <= track * 0.02 + 2 for w in wanted for track in tracks):
            self.report("reader-fill", f"{label(f)} is {length} px long; the status line shows {text!r}")

    def check_reader_status(self, rows, rules, bars, view, foot):
        ink_top, ink_bottom = rows
        if foot:
            above = [r for r in rules if r[1] < ink_top]
            if not above:
                self.report("reader-status", f"no rule above the status line at rows {ink_top}-{ink_bottom - 1}")
                return
            rule = max(above, key=lambda r: r[1])
            under = [b[1] for _, b in bars if b[1] >= ink_bottom]
            edge = min(under) if under else view[3]
            gaps = (ink_top - rule[3], edge - ink_bottom)
            where = f"rule at row {rule[1]}, ink rows {ink_top}-{ink_bottom - 1}, edge at {edge}"
        else:
            below = [r for r in rules if r[1] >= ink_bottom]
            if not below:
                self.report("reader-status", f"no rule under the status line at rows {ink_top}-{ink_bottom - 1}")
                return
            rule = min(below, key=lambda r: r[1])
            gaps = (rule[1] - ink_bottom, ink_top - view[1])
            where = f"edge at {view[1]}, ink rows {ink_top}-{ink_bottom - 1}, rule at row {rule[1]}"
        if min(gaps) < MIN_GAP_PX or abs(gaps[0] - gaps[1]) > EVEN_PX:
            gap = f"status line gaps {gaps[0]} px to the rule, {gaps[1]} px to the edge"
            self.report("reader-status", f"{gap} ({where})")

    def check_text_clip(self, t):
        v = self.view(t)
        sl, _, sr, _ = self.screen
        # A neighbor cover on Home peeks off a side; its clip is a narrow strip
        # flush with that edge, and glyphs may be cut only there.
        peek = (v[2] - v[0]) < self.screen[2] * 0.4 and (v[0] <= sl + 1 or v[2] >= sr - 1)
        if self.activity == "Home" and peek:
            cut = [g for g in t["glyphs"] if not contains(v, g)]
            if cut and all(g[1] >= v[1] and g[3] <= v[3] for g in cut):
                return
        if self.activity == "Home" and self.hangs_off_side(rect(t)):
            return
        cut = [g for g in t["glyphs"] if not contains(v, g)]
        if cut:
            self.report("text-clipped", f"{label(t)} has {len(cut)} glyph(s) cut, first {cut[0]} outside {v}")

    def check_text_text(self, a, b):
        for ga in self.glyphs(a):
            for gb in self.glyphs(b):
                region = inter(ga, gb)
                if area(region) and not self.hidden(region, a["seq"], b["seq"]):
                    self.report("text-text", f"{label(a)} {ga} overlaps {label(b)} {gb}")
                    return

    def check_text_shape(self, t, o):
        painted = self.painted(o)
        if o["kind"] == "image" and o["seq"] < t["seq"] and contains(painted, rect(t)):
            return
        zones = stroke_edges(o) if o["kind"] == "stroke" else [rect(o)]
        lo, hi = sorted((t["seq"], o["seq"]))
        for g in self.glyphs(t):
            for z in zones:
                region = inter(inter(g, z), painted)
                if area(region) and not self.hidden(region, lo, hi):
                    self.report("text-line", f"{label(t)} glyph {g} crosses {label(o)}")
                    return

    def check_text_covered(self, t, f):
        if f["seq"] < t["seq"] or f["seq"] in self.panels:
            return
        painted = self.painted(f)
        v = self.view(t)
        visible = [inter(g, v) for g in t["glyphs"] if overlaps(g, v)]
        if not self.glyphs(t):
            return
        hit = [g for g in visible if overlaps(g, painted)]
        if hit:
            self.report("text-covered", f"{label(t)} is partly hidden by {label(f)} (glyph {hit[0]})")

    def background(self, region, before):
        """Topmost fill drawn before `before` that overlaps region, and whether it covers it all."""
        top = None
        for f in self.fills:
            if f["seq"] >= before or not overlaps(self.painted(f), region):
                continue
            if top is None or f["seq"] > top["seq"]:
                top = f
        if top is None:
            return None, True
        return top, contains(self.painted(top), region)

    def check_text_background(self, t):
        for g in self.glyphs(t):
            fill, whole = self.background(g, t["seq"])
            under = fill["color"] if fill else self.page_paper(t.get("color"))
            if under == t["color"]:
                where = label(fill) if fill else "the page"
                self.report("text-fill", f"{label(t)} glyph {g} has no contrast on {where}")
                return
            if not whole:
                outside = [inter(g, z) for z in self.outside(g, fill)]
                for part in outside:
                    below, _ = self.background(part, fill["seq"])
                    if (below["color"] if below else "white") == t["color"]:
                        self.report("text-fill", f"{label(t)} glyph {g} crosses the edge of {label(fill)}")
                        return

    def outside(self, g, fill):
        p = self.painted(fill)
        parts = [(g[0], g[1], g[2], p[1]), (g[0], p[3], g[2], g[3]), (g[0], g[1], p[0], g[3]), (p[2], g[1], g[2], g[3])]
        return [z for z in parts if area(inter(g, z))]

    def check_image(self, img):
        visible = self.painted(img)
        if not remaining(visible, self.later_fills(img)):
            return
        if area(visible) and not contains(visible, rect(img)):
            if not (self.activity == "Home" and self.hangs_off_side(rect(img))):
                self.report("image-clipped", f"{label(img)} is cut to {visible}")
        for f in self.fills:
            if f["seq"] < img["seq"] or f["seq"] in self.panels:
                continue
            painted = self.painted(f)
            if overlaps(painted, visible) and not contains(painted, visible) and not contains(visible, painted):
                self.report("image-covered", f"{label(img)} is partly hidden by {label(f)}")
                return


def frames(args):
    for arg in args:
        p = Path(arg)
        if p.is_dir():
            yield from sorted(p.glob("*.layout.json"))
        else:
            yield p


def main(argv):
    paths = list(frames(argv[1:]))
    if not paths:
        print("layoutcheck: no layout files", file=sys.stderr)
        return 2
    failed = 0
    for path in paths:
        problems = Frame(path).check()
        if problems:
            failed += 1
            print(f"{path}: {len(problems)} problem(s)")
            for p in problems:
                print(f"  {p}")
    print(f"layoutcheck: {len(paths) - failed}/{len(paths)} frames clean")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
