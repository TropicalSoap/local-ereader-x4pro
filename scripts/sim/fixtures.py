"""Sample libraries for the coverage sweep, generated so every card is reproducible."""

import os
import shutil
import struct
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = ROOT / "test" / "fixtures" / "books" / "pride-and-prejudice-sample.epub"
GRID = ROOT / "scripts" / "sim" / "scenarios" / "11-grid.books"

PARAGRAPH = (
    "It was a bright cold day in the long valley, and the bells of the old abbey were striking the hour "
    "as the travellers came down from the pass. Nobody in the village had expected them before the thaw, "
    "and the innkeeper stood in his doorway with a lamp, counting the mules and wondering aloud whether "
    "the bread would last the week. <em>Nobody</em> answered him; the wind took the question away."
)


def png(width, height, seed):
    """Grayscale cover art: diagonal bands whose pitch depends on seed."""
    pitch = 9 + seed % 13
    rows = []
    for y in range(height):
        row = bytearray([0])
        for x in range(width):
            band = ((x + y * (1 + seed % 3)) // pitch) % 4
            row.append((40, 110, 180, 240)[band])
        rows.append(bytes(row))
    raw = zlib.compress(b"".join(rows), 9)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", raw) + chunk(b"IEND", b"")


def xml_escape(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def epub(path, title, author, chapters=3, paragraphs=6, cover=None, titles=None):
    """`titles` names the chapters in the TOC (default "Chapter N")."""
    if titles is not None:
        chapters = len(titles)
    label = (lambda n: titles[n - 1]) if titles is not None else (lambda n: f"Chapter {n}")
    files = {}
    manifest = []
    spine = []
    for n in range(1, chapters + 1):
        name = f"chapter{n}.xhtml"
        body = f"<h1>{xml_escape(label(n))}</h1>" + "".join(f"<p>{PARAGRAPH}</p>" for _ in range(paragraphs))
        files[f"OEBPS/{name}"] = (
            '<?xml version="1.0" encoding="utf-8"?>\n<html xmlns="http://www.w3.org/1999/xhtml"><head><title>'
            f"{xml_escape(title)}</title></head><body>{body}</body></html>"
        ).encode("utf-8")
        manifest.append(f'<item id="c{n}" href="{name}" media-type="application/xhtml+xml"/>')
        spine.append(f'<itemref idref="c{n}"/>')
    manifest.append('<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>')
    nav_points = "".join(
        f'<navPoint id="np{n}" playOrder="{n}"><navLabel><text>{xml_escape(label(n))}</text></navLabel>'
        f'<content src="chapter{n}.xhtml"/></navPoint>'
        for n in range(1, chapters + 1)
    )
    files["OEBPS/toc.ncx"] = (
        '<?xml version="1.0" encoding="UTF-8"?>'
        '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
        f'<head><meta name="dtb:uid" content="{path.stem}"/></head>'
        f'<docTitle><text>{xml_escape(title)}</text></docTitle>'
        f'<navMap>{nav_points}</navMap></ncx>'
    ).encode("utf-8")
    meta = ""
    if cover is not None:
        files["OEBPS/cover.png"] = cover
        manifest.insert(0, '<item id="cover-img" href="cover.png" media-type="image/png" properties="cover-image"/>')
        meta = '<meta name="cover" content="cover-img"/>'
    files["OEBPS/content.opf"] = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="uid">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>{xml_escape(title)}</dc:title>
    <dc:creator>{xml_escape(author)}</dc:creator>
    <dc:language>en</dc:language>
    <dc:identifier id="uid">{path.stem}</dc:identifier>
    {meta}
  </metadata>
  <manifest>{''.join(manifest)}</manifest>
  <spine>{''.join(spine)}</spine>
</package>
""".encode("utf-8")
    files["META-INF/container.xml"] = b"""<?xml version="1.0" encoding="utf-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>
"""
    with zipfile.ZipFile(path, "w") as archive:
        info = zipfile.ZipInfo("mimetype")
        info.compress_type = zipfile.ZIP_STORED
        archive.writestr(info, b"application/epub+zip")
        for name, data in files.items():
            archive.writestr(name, data, compress_type=zipfile.ZIP_DEFLATED)


def xtg_page(number, pages, heading):
    """One 480x800 1-bit page (0 = black): word-shaped blocks inside a converter's margins, then the converter's
    own footer, a page number over a progress line."""
    width, height, stride = 480, 800, 60
    bits = bytearray(b"\xff" * stride * height)

    def block(x0, y0, x1, y1):
        for y in range(y0, y1):
            for x in range(x0, x1):
                bits[y * stride + x // 8] &= ~(0x80 >> (x % 8)) & 0xFF

    top = 96
    if heading:
        block(24, top, 300, top + 30)
        top += 70
    seed = number * 7919
    for y in range(top, 736, 30):
        x = 24
        while x < 440:
            seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
            word = 18 + seed % 70
            block(x, y, min(x + word, 456), y + 14)
            x += word + 10
    block(420, 762, 456, 776)
    block(24, 785, 456, 786)
    block(24, 784, 24 + 432 * number // pages, 787)
    header = struct.pack("<IHHBBIQ", 0x00475458, width, height, 0, 0, len(bits), 0)
    return header + bytes(bits)


def xtc(path, title, author, pages, chapters):
    """An XTC book: 56-byte header, title and author, 96-byte chapter records, the page table, XTG pages."""
    meta = title.encode("utf-8")[:127].ljust(128, b"\0") + author.encode("utf-8")[:63].ljust(64, b"\0")
    records = b""
    for name, first, last in chapters:
        records += name.encode("utf-8")[:79].ljust(80, b"\0") + struct.pack("<HH", first, last).ljust(16, b"\0")
    starts = {first for _, first, _ in chapters} or {1}
    data = [xtg_page(n, pages, n in starts) for n in range(1, pages + 1)]
    chapter_offset = 56 + len(meta)
    table_offset = chapter_offset + len(records)
    data_offset = table_offset + 16 * pages
    table = b""
    offset = data_offset
    for page in data:
        table += struct.pack("<QIHH", offset, len(page), 480, 800)
        offset += len(page)
    header = struct.pack(
        "<IBBHBBBBIQQQQII", 0x00435458, 1, 0, pages, 0, 1 if title else 0, 0, 1 if chapters else 0, 1, 56,
        table_offset, data_offset, 0, chapter_offset if chapters else 0, 0,
    )
    path.write_bytes(header + meta + records + table + b"".join(data))


LONG_BOOKS = [
    (
        "long-title.epub",
        "The Extraordinary and Thoroughly Unabridged Chronicle of the Lighthouse Keeper's Seventh Daughter",
        "Wilhelmina Bartholomew-Featherstonehaugh",
        True,
    ),
    (
        "accents.epub",
        "Élisabeth et les Mémoires d'Outre-Tombe: Édition Complète et Annotée",
        "François-René de Chateaubriand",
        False,
    ),
    ("one-word.epub", "Supercalifragilisticexpialidociousness", "Anonymous", False),
    (
        "no-spaces-author.epub",
        "A Short Title",
        "Maximiliana-Konstantina-Alexandrovna Wolkonskaja-Rimsky-Korsakova",
        False,
    ),
    ("tiny.epub", "It", "X", True),
    (
        "long-cover.epub",
        "Twenty Thousand Leagues Under the Sea and Around the Moon in Eighty Days",
        "Jules Verne",
        True,
    ),
]


def build(library, sd):
    """Place `library` on the card at `sd` and return the book file names, newest first."""
    names = place(library, sd)
    newest = 1700000000 + 60 * len(names)
    for i, name in enumerate(names):
        os.utime(sd / name, (newest - 60 * i, newest - 60 * i))
    return names


def place(library, sd):
    sd.mkdir(parents=True, exist_ok=True)
    if library == "empty":
        return []
    if library == "sample":
        shutil.copy(SAMPLE, sd / SAMPLE.name)
        return [SAMPLE.name]
    if library == "grid":
        names = [n for n in (GRID / "order.txt").read_text().split() if n]
        for name in names:
            shutil.copy(GRID / name, sd / name)
        return names
    if library == "long":
        for i, (name, title, author, cover) in enumerate(LONG_BOOKS):
            epub(sd / name, title, author, cover=png(240, 360, i) if cover else None)
        return [b[0] for b in LONG_BOOKS]
    if library == "nocovers":
        names = []
        for i in range(9):
            name = f"plain-{i:02d}.epub"
            epub(sd / name, f"Plain Book Number {i + 1} With No Art", f"Author {chr(65 + i)}. Writer", chapters=1)
            names.append(name)
        return names
    if library == "xtc":
        chapters = [("The Harbour", 1, 3), ("The Road North", 4, 6), ("The Last Bridge", 7, 9)]
        xtc(sd / "harbour.xtc", "The Harbour and the Road", "Ada Marlowe", 9, chapters)
        return ["harbour.xtc"]
    if library == "xtc-plain":
        xtc(sd / "plain.xtc", "", "", 6, [])
        return ["plain.xtc"]
    if library == "many":
        names = []
        for i in range(40):
            name = f"book-{i:02d}.epub"
            title = f"Collected Stories, Volume {i + 1}" if i % 3 else f"The Book of {i + 1} Winters"
            epub(sd / name, title, f"Writer {i + 1}", chapters=1, paragraphs=2, cover=png(160, 240, i) if i % 4 == 0 else None)
            names.append(name)
        return names
    raise ValueError(f"unknown library {library}")
