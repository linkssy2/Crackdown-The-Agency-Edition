"""Rebuild PC menus and detailed traffic locally from the verified disc and DLC."""
import hashlib
from pathlib import Path
import tempfile

import build_native_options as menus
import build_tu6_options as dlc
import prepare_traffic_lod as traffic
from game_files import PACKS, verify_file


MENU = Path("native-menus")
DLC = MENU / "Scene_CommonDLC.xzp"
TRAFFIC = Path("max-traffic/crowdConcat.ccf")
FILES = [MENU / rel for rel in menus.SOURCES] + [DLC, TRAFFIC]
# SHA-256 of the ordered SHA-256 digests of the known-good PC runtime files.
EXPECTED = "e9266ea07abe985b31c583a03071b250b77d23828ab47fd110912a836d1b40d8"


def _target(root, relative):
    path = root / relative
    resolved = path.resolve()
    if resolved != path.absolute() or not resolved.is_relative_to(root.absolute()):
        raise ValueError(f"Refusing a redirected overlay path at {path}")
    return path


def overlays_ready(game_dir):
    # Match the runtime's whole-tree check. An unrecognized file would make
    # the game silently fall back to the original Xbox settings screens.
    menu = _target(game_dir, MENU)
    if menu.is_dir():
        for entry in menu.rglob("*"):
            rel = entry.relative_to(game_dir)
            if entry.is_symlink() or getattr(entry, "is_junction", lambda: False)():
                raise ValueError(f"Refusing a redirected menu path at {entry}")
            if entry.is_dir():
                continue
            if entry.is_file() and (rel in FILES or rel == MENU / "manifest.json" or
                                    entry.name in (".directory", ".DS_Store", "desktop.ini", "Thumbs.db")):
                continue
            raise ValueError(f"Move the unexpected file {entry} outside native-menus, then try again.")
    digest = hashlib.sha256()
    for rel in FILES:
        path = _target(game_dir, rel)
        if not path.is_file():
            return False
        with path.open("rb") as stream:
            file_hash = hashlib.sha256()
            for data in iter(lambda: stream.read(1 << 20), b""):
                file_hash.update(data)
            digest.update(file_hash.digest())
    return digest.hexdigest() == EXPECTED


def _dlc_menu(assets):
    # Pinned Free-For-All, XUIFrontEnd/Scene_CommonDLC.xzp. See xex/package.cpp.
    # The 11-block header precedes one hash table per 170 blocks plus one level 1 table.
    pack = PACKS[2]
    path = _target(assets, pack[1])
    verify_file(path, pack)
    first, size = 16333, 15807551
    data = bytearray()
    with path.open("rb") as stream:
        for block in range(first, first + (size + 4095) // 4096):
            stream.seek((11 + block + block // 170 + 2) * 4096)
            data.extend(stream.read(min(4096, size - len(data))))
    return dlc.build(bytes(data), assets)


def prepare_overlays(assets, game_dir):
    """The setup lock protects publication. A failed or interrupted build can be repeated."""
    if overlays_ready(game_dir):
        return
    if game_dir.resolve().is_relative_to(assets.resolve()):
        raise ValueError("Overlay output must be outside the source assets.")
    for rel in FILES:
        path = _target(game_dir, rel)
        if path.exists() and not path.is_file():
            raise ValueError(f"Expected a generated file at {path}")
    with tempfile.TemporaryDirectory(prefix=".overlays-", dir=game_dir) as work:
        stage = Path(work)
        # Verify the whole set before replacing any previous generated file.
        (stage / MENU).mkdir()
        (stage / DLC).write_bytes(_dlc_menu(assets))
        packages = menus.build_all(assets)[1]
        for name, data in packages.items():
            path = _target(stage, MENU / name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (stage / TRAFFIC).parent.mkdir()
        (stage / TRAFFIC).write_bytes(traffic.build(assets))
        if not overlays_ready(stage):
            raise ValueError("PC menu or traffic generation failed verification.")
        for rel in FILES:
            path = _target(game_dir, rel)
            path.parent.mkdir(parents=True, exist_ok=True)
            (stage / rel).replace(path)
