#!/usr/bin/env python3
"""Build the direction E sample library: three illustrated public-domain books and nine without art."""

import io
import zipfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "scenarios" / "11-grid.books"
COVERS = Path("/tmp/covers")

PARAGRAPH = (
    "You will rejoice to hear that no disaster has accompanied the commencement of an enterprise "
    "which you have regarded with such evil forebodings. I arrived here yesterday, and my first "
    "task is to assure my dear sister of my welfare and increasing confidence in the success of my undertaking."
)


def png_bytes(src: Path) -> bytes:
    image = Image.open(src).convert("RGB")
    image.thumbnail((320, 480))
    buf = io.BytesIO()
    image.save(buf, format="PNG", optimize=True)
    return buf.getvalue()


def epub(path: Path, title: str, author: str, paragraphs: int, cover: bytes | None) -> None:
    chapter = (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>'
        + title
        + "</title></head><body><h1>"
        + title
        + "</h1>"
        + "".join(f"<p>{PARAGRAPH}</p>" for _ in range(paragraphs))
        + "</body></html>"
    )
    manifest = [
        '<item id="chap" href="chapter.xhtml" media-type="application/xhtml+xml"/>',
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>',
    ]
    meta = ""
    files = {"OEBPS/chapter.xhtml": chapter.encode("utf-8")}
    if cover is not None:
        meta = '<meta name="cover" content="cover-img"/>'
        manifest.insert(
            0, '<item id="cover-img" href="cover.png" media-type="image/png" properties="cover-image"/>'
        )
        files["OEBPS/cover.png"] = cover
    opf = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="uid">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>{title}</dc:title>
    <dc:creator>{author}</dc:creator>
    <dc:language>en</dc:language>
    <dc:identifier id="uid">{path.stem}</dc:identifier>
    {meta}
  </metadata>
  <manifest>
    {''.join(manifest)}
  </manifest>
  <spine>
    <itemref idref="chap"/>
  </spine>
</package>
"""
    container = """<?xml version="1.0" encoding="utf-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>
  </rootfiles>
</container>
"""
    ncx = f"""<?xml version="1.0" encoding="UTF-8"?>
<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">
  <head><meta name="dtb:uid" content="{path.stem}"/></head>
  <docTitle><text>{title}</text></docTitle>
  <navMap>
    <navPoint id="np1" playOrder="1">
      <navLabel><text>Chapter 1</text></navLabel>
      <content src="chapter.xhtml"/>
    </navPoint>
  </navMap>
</ncx>
"""
    files["OEBPS/toc.ncx"] = ncx.encode("utf-8")
    files["OEBPS/content.opf"] = opf.encode("utf-8")
    files["META-INF/container.xml"] = container.encode("utf-8")
    with zipfile.ZipFile(path, "w") as archive:
        info = zipfile.ZipInfo("mimetype")
        info.compress_type = zipfile.ZIP_STORED
        archive.writestr(info, b"application/epub+zip")
        for name, data in files.items():
            archive.writestr(name, data)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    art = {
        "frankenstein.epub": ("Frankenstein", "Mary Shelley", COVERS / "frankenstein.jpg", 24),
        "alice.epub": ("Alice's Adventures in Wonderland", "Lewis Carroll", COVERS / "alice.png", 4),
        "sherlock.epub": ("The Adventures of Sherlock Holmes", "Arthur Conan Doyle", COVERS / "sherlock.jpg", 4),
    }
    plain = [
        ("pride.epub", "Pride and Prejudice", "Jane Austen"),
        ("moby-dick.epub", "Moby Dick", "Herman Melville"),
        ("dracula.epub", "Dracula", "Bram Stoker"),
        ("jekyll.epub", "The Strange Case of Dr Jekyll and Mr Hyde", "Robert Louis Stevenson"),
        ("war-of-the-worlds.epub", "The War of the Worlds", "H. G. Wells"),
        ("time-machine.epub", "The Time Machine", "H. G. Wells"),
        ("two-cities.epub", "A Tale of Two Cities", "Charles Dickens"),
        ("dorian-gray.epub", "The Picture of Dorian Gray", "Oscar Wilde"),
        ("odyssey.epub", "The Odyssey", "Homer"),
    ]
    order = []
    for name, (title, author, cover_path, paragraphs) in art.items():
        epub(OUT / name, title, author, paragraphs, png_bytes(cover_path))
        order.append(name)
    for name, title, author in plain:
        epub(OUT / name, title, author, 2, None)
        order.append(name)
    (OUT / "order.txt").write_text("\n".join(order) + "\n", encoding="utf-8")
    print(f"wrote {len(order)} books to {OUT}")


if __name__ == "__main__":
    main()
