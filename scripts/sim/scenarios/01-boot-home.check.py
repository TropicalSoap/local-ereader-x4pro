#!/usr/bin/env python3
"""01 reaches every kept overhaul screen, starting from boot."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from walkcheck import check_walk


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    check_walk(out, "01")


if __name__ == "__main__":
    main()
