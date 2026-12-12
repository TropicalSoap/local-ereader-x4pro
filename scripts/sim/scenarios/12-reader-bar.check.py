#!/usr/bin/env python3
"""A seeded daily goal must not paint a bar over the reader page."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import load, require_reader


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    require_reader(
        [
            out / "12-reader.png",
            out / "12-reader-page2.png",
            out / "12-reader-page3.png",
        ]
    )
    print("12: ok")


if __name__ == "__main__":
    main()
