#!/usr/bin/env python3
"""The shelved sample stays on the grid after Settings and after Files."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import require_shelf


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    for name in ("a-shelf.png", "a-shelf-from-settings.png", "a-shelf-from-files.png"):
        require_shelf(out / name)
    print("shelf-from-settings: ok")


if __name__ == "__main__":
    main()
