#!/usr/bin/env python3
"""Launch the Aurelius X4 Pro UC8179 simulator twice and check the panels.

The program under test is .pio/build/simulator_x4_pro_uc8179/program, the
native build of this firmware. A tiny EPUB is placed on the virtual SD card
(fs_/books). Each launch screenshots the shelf, taps the Aurelius mark,
screenshots History, and quits.
"""

import os
import re
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ENV = "simulator_x4_pro_uc8179"
PROGRAM = ROOT / ".pio" / "build" / ENV / "program"
FONT = ROOT / "lib" / "EpdFont" / "builtinFonts" / "ubuntu_12_regular.h"
TITLE = "SIMBOOKPROBE"
# Drawn only on the History list, in the same UI face as the shelf title.
# The shelf header uses the build version, which is not this string.
HISTORY = "1.6.5-x4pro-r40"
BOOK_PATH = "/books/SIMBOOKPROBE.epub"
PANEL_W = 800
PANEL_H = 480

# The shelf is up within the first second. The tap is the Aurelius mark,
# which opens History. A later clock tick is not enough. The post frame
# has to show HISTORY.
PRE_MS = 4000
ACTION_MS = 5500
POST_MS = 8000
QUIT_MS = 9000


def write_epub(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    opf = f"""<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="uid">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:identifier id="uid">simbookprobe</dc:identifier>
    <dc:title>{TITLE}</dc:title>
    <dc:language>en</dc:language>
    <dc:creator>Probe</dc:creator>
  </metadata>
  <manifest>
    <item id="chap" href="chapter.xhtml" media-type="application/xhtml+xml"/>
  </manifest>
  <spine>
    <itemref idref="chap"/>
  </spine>
</package>
"""
    chapter = f"""<?xml version="1.0" encoding="UTF-8"?>
<html xmlns="http://www.w3.org/1999/xhtml">
  <head><title>{TITLE}</title></head>
  <body><h1>{TITLE}</h1><p>One paragraph so the shelf has a book to draw.</p></body>
</html>
"""
    container = """<?xml version="1.0" encoding="UTF-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>
  </rootfiles>
</container>
"""
    if path.exists():
        path.unlink()
    with zipfile.ZipFile(path, "w") as zf:
        info = zipfile.ZipInfo("mimetype")
        info.compress_type = zipfile.ZIP_STORED
        zf.writestr(info, "application/epub+zip")
        zf.writestr("META-INF/container.xml", container)
        zf.writestr("OEBPS/content.opf", opf)
        zf.writestr("OEBPS/chapter.xhtml", chapter)


def _c_array_numbers(text: str, name: str):
    match = re.search(rf"static const \w+ {name}\[[^\]]*\] = \{{(.*?)\}};", text, re.S)
    if not match:
        raise SystemExit(f"missing {name} in {FONT}")
    body = match.group(1)
    body = re.sub(r"//.*?$", "", body, flags=re.M)
    nums = re.findall(r"-?0x[0-9A-Fa-f]+|-?\d+", body)
    return [int(n, 0) for n in nums]


def load_font_template(text: str):
    header = FONT.read_text(encoding="utf-8", errors="replace")
    bitmaps = bytes(_c_array_numbers(header, "ubuntu_12_regularBitmaps") )
    glyphs_raw = _c_array_numbers(header, "ubuntu_12_regularGlyphs")
    intervals = _c_array_numbers(header, "ubuntu_12_regularIntervals")
    glyphs = []
    for i in range(0, len(glyphs_raw), 7):
        w, h, adv, left, top, _length, offset = glyphs_raw[i : i + 7]
        glyphs.append((w, h, adv, left, top, offset))
    spans = []
    for i in range(0, len(intervals), 3):
        spans.append(tuple(intervals[i : i + 3]))

    def glyph_index(cp):
        for first, last, offset in spans:
            if first <= cp <= last:
                return offset + (cp - first)
        raise SystemExit(f"font has no U+{cp:04X}")

    pieces = []
    cursor = 0
    min_x = 0
    min_y = 0
    max_x = 1
    max_y = 1
    placed = []
    for ch in text:
        w, h, adv, left, top, offset = glyphs[glyph_index(ord(ch))]
        x = cursor + left
        y = -top
        placed.append((x, y, w, h, offset))
        min_x = min(min_x, x)
        min_y = min(min_y, y)
        max_x = max(max_x, x + w)
        max_y = max(max_y, y + h)
        cursor += (adv + 8) >> 4
    width = max_x - min_x
    height = max_y - min_y
    ink = np.zeros((height, width), dtype=bool)
    for x, y, w, h, offset in placed:
        if w == 0 or h == 0:
            continue
        row_bytes = (w + 7) // 8
        raw = bitmaps[offset : offset + row_bytes * h]
        for row in range(h):
            for col in range(w):
                bit_index = row * w + col
                byte = raw[bit_index >> 3]
                if (byte >> (7 - (bit_index & 7))) & 1:
                    ink[y - min_y + row, x - min_x + col] = True
    if int(ink.sum()) < 20:
        raise SystemExit("font template rendered almost no ink")
    return ink


def read_bmp(path: Path):
    data = path.read_bytes()
    if data[:2] != b"BM":
        raise SystemExit(f"{path} is not a BMP")
    pixel_off = struct.unpack_from("<I", data, 10)[0]
    dib = struct.unpack_from("<I", data, 14)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    planes, bpp = struct.unpack_from("<HH", data, 26)
    if planes != 1 or bpp not in (24, 32):
        raise SystemExit(f"{path} is {bpp}-bit, expected 24 or 32")
    bottom_up = height > 0
    height = abs(height)
    row_stride = ((width * (bpp // 8) + 3) // 4) * 4
    pixels = data[pixel_off:]
    rgb = np.zeros((height, width, 3), dtype=np.uint8)
    for row in range(height):
        src = row if not bottom_up else height - 1 - row
        start = src * row_stride
        row_bytes = pixels[start : start + width * (bpp // 8)]
        if bpp == 24:
            px = np.frombuffer(row_bytes, dtype=np.uint8).reshape(width, 3)
            rgb[row, :, 0] = px[:, 2]
            rgb[row, :, 1] = px[:, 1]
            rgb[row, :, 2] = px[:, 0]
        else:
            px = np.frombuffer(row_bytes, dtype=np.uint8).reshape(width, 4)
            rgb[row, :, 0] = px[:, 2]
            rgb[row, :, 1] = px[:, 1]
            rgb[row, :, 2] = px[:, 0]
    return width, height, rgb


def panel_scale(width, height):
    for k in range(1, 5):
        if (width, height) == (PANEL_W * k, PANEL_H * k):
            return k, "landscape"
        if (width, height) == (PANEL_H * k, PANEL_W * k):
            return k, "portrait"
    return None, None


def not_flat(rgb) -> bool:
    # The e-ink framebuffer is nearly bilevel. A blank panel is one color.
    luma = rgb.astype(np.int16).sum(axis=2)
    dark = int((luma < 180 * 3).sum())
    bright = int((luma > 230 * 3).sum())
    total = luma.shape[0] * luma.shape[1]
    return dark > total // 200 and bright > total // 5


def title_visible(rgb, template) -> bool:
    luma = rgb.astype(np.int16).sum(axis=2)
    ink = luma < 160 * 3
    th, tw = template.shape
    ih, iw = ink.shape
    if th >= ih or tw >= iw:
        return False
    sheet = ink.astype(np.int32)
    integral = np.pad(sheet, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    ys, xs = np.nonzero(template)
    paper_y, paper_x = np.nonzero(~template)
    need = int(template.sum())
    paper = int((~template).sum())
    # A solid black cover matches every dark letter. The gaps inside the
    # word have to land on paper too.
    for y in range(0, ih - th, 2):
        row = integral[y : y + th + 1]
        for x in range(0, iw - tw, 2):
            window_ink = row[th, x + tw] - row[0, x + tw] - row[th, x] + row[0, x]
            if window_ink < need // 2 or window_ink > need * 3:
                continue
            window = sheet[y : y + th, x : x + tw]
            if int(window[ys, xs].sum()) < int(need * 0.8):
                continue
            if paper and int((~window.astype(bool))[paper_y, paper_x].sum()) < int(paper * 0.8):
                continue
            return True
    return False


def launch(run_dir: Path) -> subprocess.CompletedProcess:
    run_dir.mkdir(parents=True, exist_ok=True)
    pre = run_dir / "pre.bmp"
    post = run_dir / "post.bmp"
    for old in (pre, post):
        if old.exists():
            old.unlink()
    env = os.environ.copy()
    env["CROSSPOINT_SIM_INPUT_SCRIPT"] = f"{ACTION_MS}:TAP:80,24;{QUIT_MS}:QUIT"
    env["CROSSPOINT_SIM_SCREENSHOTS"] = f"{PRE_MS}:{pre};{POST_MS}:{post}"
    # Headless. xvfb-run supplies a real SDL video driver.
    cmd = [
        "xvfb-run",
        "-a",
        "-s",
        "-screen 0 1280x1024x24",
        str(PROGRAM),
    ]
    log = subprocess.run(
        cmd,
        cwd=ROOT,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=QUIT_MS / 1000 + 30,
    )
    (run_dir / "stdout.log").write_text(log.stdout, encoding="utf-8", errors="replace")
    return log


def main() -> int:
    if not PROGRAM.is_file():
        print(f"missing {PROGRAM}; build with: pio run -e {ENV}", file=sys.stderr)
        return 1
    write_epub(ROOT / "fs_" / "books" / "SIMBOOKPROBE.epub")
    shelf_mark = load_font_template(TITLE)
    history_mark = load_font_template(HISTORY)
    failures = []
    sizes = []
    for index in (1, 2):
        run_dir = ROOT / ".pio" / "sim-check" / f"run{index}"
        # The goal harness reads scratch copies. The in-repo run dir is only
        # the working location; callers copy the artifacts out.
        try:
            result = launch(run_dir)
        except subprocess.TimeoutExpired as exc:
            failures.append(f"run{index} timed out")
            if exc.stdout:
                (run_dir / "stdout.log").write_text(exc.stdout, encoding="utf-8", errors="replace")
            continue
        text = (run_dir / "stdout.log").read_text(encoding="utf-8", errors="replace")
        if result.returncode != 0:
            failures.append(f"run{index} exit {result.returncode}")
        if "UC8179" not in text or "X4 Pro" not in text:
            failures.append(f"run{index} identity line missing X4 Pro UC8179")
        pre = run_dir / "pre.bmp"
        post = run_dir / "post.bmp"
        if not pre.is_file() or not post.is_file():
            failures.append(f"run{index} missing screenshots")
            continue
        pw, ph, pre_rgb = read_bmp(pre)
        ow, oh, post_rgb = read_bmp(post)
        scale, orient = panel_scale(pw, ph)
        if scale is None or (ow, oh) != (pw, ph):
            failures.append(f"run{index} panel {pw}x{ph} then {ow}x{oh}")
        else:
            sizes.append((pw, ph, orient))
        if not not_flat(pre_rgb) or not not_flat(post_rgb):
            failures.append(f"run{index} flat panel")
        if pre.read_bytes() == post.read_bytes():
            failures.append(f"run{index} scripted input did not change the panel")
        if scale:
            pre_view = pre_rgb[::scale, ::scale]
            post_view = post_rgb[::scale, ::scale]
            if not title_visible(pre_view, shelf_mark):
                failures.append(f"run{index} shelf frame does not show {TITLE}")
            if title_visible(pre_view, history_mark):
                failures.append(f"run{index} shelf frame already shows History")
            if not title_visible(post_view, history_mark):
                failures.append(f"run{index} post frame does not show History ({HISTORY})")
    if len(sizes) == 2 and sizes[0][:2] != sizes[1][:2]:
        failures.append(f"panel size changed between launches: {sizes[0]} vs {sizes[1]}")
    if failures:
        print("FAIL")
        for item in failures:
            print(item)
        return 1
    width, height, orient = sizes[0]
    print(f"OK {width}x{height} {orient} shelf {TITLE} then History {HISTORY}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
