"""Prepare only the approved application icon from the supplied title metadata."""
import hashlib
from pathlib import Path
import struct

TITLE_ICON = "047fdb84ec013e619ee22c0ee0d240ba8682bc9279d83180a05ee4de3f3df313"


def prepare(root, dest):
    # The signed package's title thumbnail is the original 64-pixel Agency emblem.
    package = root / "assets/dlc-packages/4D5307DC/00000002/AA10729E62721B4EAF674486684E31CD9B94AC4F4D"
    with package.open("rb") as source:
        source.seek(0x571A)
        data = source.read(4885)
    if hashlib.sha256(data).hexdigest() != TITLE_ICON:
        raise ValueError("Unexpected title thumbnail in Free-For-All")
    w, h = struct.unpack_from(">II", data, 16)
    icon = struct.pack("<HHHBBBBHHII", 0, 1, 1, w, h, 0, 0, 1, 32, len(data), 22) + data
    dest.mkdir(parents=True, exist_ok=True)
    for name, content in (("Agency-release.png", data), ("Agency-release.ico", icon)):
        path = dest / name
        if path.exists():
            if path.read_bytes() != content:
                raise ValueError(f"Unexpected contents in {path}")
            continue
        with path.open("xb") as output:
            output.write(content)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    prepare(root, root / "out/launcher")
