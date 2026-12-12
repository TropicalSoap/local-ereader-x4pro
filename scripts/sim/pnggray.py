"""Read the simulator's 8-bit grayscale PNGs."""

import struct
import zlib
from pathlib import Path


def load_gray(path):
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: not a png")
    pos = 8
    width = height = None
    idat = b""
    while pos + 8 <= len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        ctype = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit, color = struct.unpack(">IIBB", chunk[:10])
            if bit != 8 or color != 0:
                raise SystemExit(f"{path}: expected 8-bit gray, got bit={bit} color={color}")
        elif ctype == b"IDAT":
            idat += chunk
        elif ctype == b"IEND":
            break
    if width is None:
        raise SystemExit(f"{path}: missing IHDR")
    raw = zlib.decompress(idat)
    stride = width + 1
    rows = []
    prev = bytearray(width)
    for y in range(height):
        row = raw[y * stride : (y + 1) * stride]
        filt = row[0]
        cur = bytearray(row[1:])
        if filt == 1:
            for i in range(width):
                left = cur[i - 1] if i else 0
                cur[i] = (cur[i] + left) & 255
        elif filt == 2:
            for i in range(width):
                cur[i] = (cur[i] + prev[i]) & 255
        elif filt == 3:
            for i in range(width):
                left = cur[i - 1] if i else 0
                cur[i] = (cur[i] + ((left + prev[i]) // 2)) & 255
        elif filt == 4:
            for i in range(width):
                a = cur[i - 1] if i else 0
                b = prev[i]
                c = prev[i - 1] if i else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                cur[i] = (cur[i] + pr) & 255
        elif filt != 0:
            raise SystemExit(f"{path}: bad filter {filt}")
        rows.append(bytes(cur))
        prev = cur
    return width, height, rows


def require_portrait(path, width, height):
    if width != 480 or height != 800:
        raise SystemExit(f"{path}: expected logical 480x800, got {width}x{height}")


def count_ink(rows, x0, y0, x1, y1, thresh=128):
    n = 0
    for y in range(y0, y1):
        row = rows[y]
        n += sum(1 for x in range(x0, x1) if row[x] < thresh)
    return n


def ink_bands(rows, x0, x1, y0, y1, thresh=128):
    ys = [y for y in range(y0, y1) if any(rows[y][x] < thresh for x in range(x0, x1))]
    if not ys:
        return []
    bands = [[ys[0], ys[0]]]
    for y in ys[1:]:
        if y <= bands[-1][1] + 1:
            bands[-1][1] = y
        else:
            bands.append([y, y])
    return bands


def require_gap(path, rows, x0, x1, y0, y1, min_gap):
    bands = ink_bands(rows, x0, x1, y0, y1)
    if len(bands) < 2:
        raise SystemExit(f"{path}: expected two text bands in {x0},{y0}-{x1},{y1}, got {bands}")
    gap = bands[1][0] - bands[0][1] - 1
    if gap < min_gap:
        raise SystemExit(f"{path}: text bands overlap or sit too close (gap {gap}px, bands {bands[:3]})")
    return gap


def region_diff(a_rows, b_rows, x0, y0, x1, y1):
    n = 0
    for y in range(y0, y1):
        ra = a_rows[y]
        rb = b_rows[y]
        n += sum(1 for x in range(x0, x1) if ra[x] != rb[x])
    return n
