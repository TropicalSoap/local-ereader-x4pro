#!/usr/bin/env python3
"""Prove a change drew nothing different: compare every PNG frame in two sim output trees.

Run the same scenarios or sweep with an old and a new simulator build, then:

  python3 scripts/sim/framecompare.py OLD_DIR NEW_DIR

Frames are matched by their path under each tree and compared byte for byte
(the PNG writer is deterministic, so equal bytes mean equal pixels). Exits 1
when any frame differs or exists in only one tree.
"""

import hashlib
import sys
from pathlib import Path


def frames(root: Path) -> dict[str, str]:
    return {str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(root.rglob("*.png"))}


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    old, new = frames(Path(sys.argv[1])), frames(Path(sys.argv[2]))
    only_old = sorted(set(old) - set(new))
    only_new = sorted(set(new) - set(old))
    differ = sorted(k for k in old.keys() & new.keys() if old[k] != new[k])
    for label, names in (("only in old", only_old), ("only in new", only_new), ("differs", differ)):
        for n in names[:20]:
            print(f"{label}: {n}")
        if len(names) > 20:
            print(f"{label}: ... and {len(names) - 20} more")
    same = len(old.keys() & new.keys()) - len(differ)
    print(f"framecompare: {same} identical, {len(differ)} differ, {len(only_old)} only in old, {len(only_new)} only in new")
    return 1 if (differ or only_old or only_new) else 0


if __name__ == "__main__":
    sys.exit(main())
