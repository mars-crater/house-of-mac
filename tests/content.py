"""Verify depot files in the merged port without modifying either tree (Python 3.11+)."""
import argparse
import hashlib
import sys
from pathlib import Path


BASE = "611791"
# SHA-256 covers ordered relative names and individual file hashes.
DEPOTS = {
    BASE: (6233459705, "ad2bc1d7cfe38952bd07cad1589dda7793c41da47684c92c2205a6a082091081"),
    "611799": (247672034, "8454e4261ad0bd18e12a50fdc05ac3ddac7fbea99fe4abb3f2b7170dc34a3859"),
    "944540": (1248948520, "bb566333cd8d3e2f312daf1ff7389643603893f3409761d2e75edda1201fa7dd"),
}


def verify(depot, source, installed):
    expected_bytes, expected_tree = DEPOTS[depot]
    tree = hashlib.sha256()
    total = count = 0
    valid = True
    for path in sorted(source.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(source)
        if depot == BASE and rel.as_posix() in ("Eek/House Party/Player.log", "Eek/House Party/Player-prev.log"):
            continue  # Unity output from earlier runs, absent in the pinned manifest.
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").digest()
        tree.update(rel.as_posix().encode() + b"\0" + digest)
        count += 1
        total += path.stat().st_size
        dest = installed / rel
        if dest.is_file():
            with dest.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").digest() == digest:
                    continue
        print(f"Missing or different: {rel}", file=sys.stderr)
        valid = False
    print(f"{source.name}: {count} files, {total} bytes, tree {tree.hexdigest()}")
    return valid and count > 0 and total == expected_bytes and tree.hexdigest() == expected_tree


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("depot", choices=DEPOTS)
    parser.add_argument("source", type=Path)
    parser.add_argument("installed", type=Path)
    args = parser.parse_args()
    sys.exit(not verify(args.depot, args.source, args.installed))
