#!/usr/bin/env python3
"""Books dropped in the card root are shelved into /Books; their caches and Recents cover must follow.

An EPUB, a TXT and an XTC sit in the root, each with a cache folder under its own prefix (epub_, txt_,
xtc_, named by a hash of the book path) holding a marker file, and the EPUB is a recent book whose cover
lives in its cache folder. After a boot the books are in /Books, every cache folder has moved under the
hash of the new path (so the book reopens where it was), and Recents points at the moved cover.

  AURELIUS_SIM_BIN=.pio/build/sim/program python3 scripts/sim/shelfcache.py
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = Path(os.environ.get("AURELIUS_SIM_BIN", ROOT / ".pio" / "build" / "sim" / "program"))
OUT = Path(os.environ.get("AURELIUS_SHELFCACHE_OUT", ROOT / "sim-out" / "shelfcache"))
SAMPLE = ROOT / "test" / "fixtures" / "books" / "pride-and-prejudice-sample.epub"

HASH_SRC = r"""
#include <functional>
#include <iostream>
#include <string>
int main(int argc, char** argv) { for (int i = 1; i < argc; ++i) std::cout << std::hash<std::string>{}(argv[i]) << "\n"; }
"""

BOOKS = [("pride.epub", "epub_"), ("notes.txt", "txt_"), ("comic.xtc", "xtc_"), ("strip.xtch", "xtc_")]


def hashes(paths):
    """std::hash of each path, as the firmware's cache folders use (same standard library as the sim)."""
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "h.cpp"
        src.write_text(HASH_SRC)
        exe = Path(tmp) / "h"
        subprocess.run(["c++", "-std=c++17", "-o", str(exe), str(src)], check=True)
        out = subprocess.run([str(exe), *paths], check=True, capture_output=True, text=True).stdout.split()
    return dict(zip(paths, out))


def main():
    card = OUT / "sd"
    shutil.rmtree(OUT, ignore_errors=True)
    (card / ".crosspoint").mkdir(parents=True)
    old_paths = [f"/{name}" for name, _ in BOOKS]
    new_paths = [f"/Books/{name}" for name, _ in BOOKS]
    h = hashes(old_paths + new_paths)

    for name, prefix in BOOKS:
        data = SAMPLE.read_bytes() if name.endswith(".epub") else b"placeholder " + name.encode()
        (card / name).write_bytes(data)
        cache = card / ".crosspoint" / f"{prefix}{h['/' + name]}"
        cache.mkdir()
        (cache / "progress.bin").write_bytes(b"marker " + name.encode())
    epub_cache_old = f"/.crosspoint/epub_{h['/pride.epub']}"
    (card / epub_cache_old[1:] / "cover.bmp").write_bytes(b"BM")
    recent = {"books": [{"path": "/pride.epub", "title": "Pride", "author": "Austen",
                         "coverBmpPath": f"{epub_cache_old}/cover.bmp", "progress": 10}]}
    (card / ".crosspoint" / "recent.json").write_text(json.dumps(recent))
    (card / ".crosspoint" / "settings.json").write_text(json.dumps({"uiTheme": 6, "aureliusThemeMigrated": 1}))

    env = dict(os.environ, AURELIUS_SIM_SD=str(card), AURELIUS_SIM_OUT=str(OUT))
    proc = subprocess.run([str(BIN)], input="wait 4000\nquit\n", text=True, cwd=OUT, env=env,
                          capture_output=True, timeout=120)
    (OUT / "sim.log").write_text(proc.stdout + proc.stderr)

    problems = []
    for name, prefix in BOOKS:
        if (card / name).exists() or not (card / "Books" / name).exists():
            problems.append(f"{name}: was not shelved into /Books")
            continue
        old = card / ".crosspoint" / f"{prefix}{h['/' + name]}"
        new = card / ".crosspoint" / f"{prefix}{h['/Books/' + name]}"
        if old.exists():
            problems.append(f"{name}: cache folder {old.name} stayed behind")
        if not (new / "progress.bin").exists():
            problems.append(f"{name}: cache folder did not move to {new.name} (it would reopen at page 1)")
    got = json.loads((card / ".crosspoint" / "recent.json").read_text())["books"][0]
    new_cover = f"/.crosspoint/epub_{h['/Books/pride.epub']}/cover.bmp"
    if got["path"] != "/Books/pride.epub":
        problems.append(f"recent path is {got['path']}")
    if got["coverBmpPath"] != new_cover:
        problems.append(f"recent cover is {got['coverBmpPath']}, expected {new_cover}")
    if problems:
        print("\n".join(problems))
        sys.exit(1)
    print("shelf-cache: ok (epub, txt, xtc, xtch caches and the recent cover followed their books)")


if __name__ == "__main__":
    main()
