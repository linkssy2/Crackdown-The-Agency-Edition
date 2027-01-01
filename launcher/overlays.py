"""Rebuild PC menus, traffic and optional world data locally from verified assets."""
import hashlib
from pathlib import Path
import struct
import tempfile
import zlib

import build_native_options as menus
import build_tu6_options as dlc
import prepare_traffic_lod as traffic
from game_files import PACKS, verify_file


MENU = Path("native-menus")
DLC = MENU / "Scene_CommonDLC.xzp"
TRAFFIC = Path("max-traffic/crowdConcat.ccf")
FILES = [MENU / rel for rel in menus.SOURCES] + [DLC, TRAFFIC]
BASE_FILES = [rel for rel in FILES if rel != DLC]
# Hash the ordered disc overlay digests independently of the Free-For-All menu.
EXPECTED = "301bd07155e320146c17181b84b06d57c5d14055330f3235886e70c9c695deb9"
WORLD = Path("cache/world-v1.bin")
WORLD_SIZE = 1028202496
WORLD_SHA256 = "a34224e99fa733ba75add3eb4ee6e1efec56829c2c17be972f222f1c3d771549"


def _target(root, relative):
    path = root / relative
    resolved = path.resolve()
    if resolved != path.absolute() or not resolved.is_relative_to(root.absolute()):
        raise ValueError(f"Refusing a redirected overlay path at {path}")
    return path


def _file_digest(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for data in iter(lambda: stream.read(1 << 20), b""):
            digest.update(data)
    return digest.digest()


def world_requested(game_dir):
    return _target(game_dir, "NativeWorld.txt").is_file()


def prepare_world(assets, game_dir, say):
    """Publish complete, unrelocated visual blocks in disc catalogue order."""
    if not world_requested(game_dir):
        return
    target = _target(game_dir, WORLD)
    if target.is_relative_to(assets.resolve()):
        raise ValueError("World cache must be outside the source assets.")
    if target.is_file() and target.stat().st_size == WORLD_SIZE and _file_digest(target).hex() == WORLD_SHA256:
        return
    say("progress 0.956 Preparing city geometry")
    name = "fullcity_0100_EnvironmentBlocks"
    src = _target(assets, name + ".dff")
    archive = _target(assets, "Streaming/" + name + ".resblock")
    if src.stat().st_size != 20583376 or archive.stat().st_size != 448243712:
        raise ValueError("Unexpected environment archive size.")
    target.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as staging, archive.open("rb") as data:
        output = Path(staging) / WORLD.name
        digest = hashlib.sha256()
        counts = {"Ren_LOD1_cStaticEnvironment": 0, "Ren_LOD3_cStaticEnvironment": 0}
        try:
            directory = traffic.inflate(src.read_bytes(), 46629272)
            if struct.unpack_from("<I", directory, 250)[0] != 1041:
                raise ValueError("Unexpected environment block count.")
            with output.open("xb") as out:
                for i in range(1041):
                    entry = 254 + 344 * i
                    pool = directory[entry+256:entry+320].decode("utf-16-le").split("\0", 1)[0]
                    if pool not in counts:
                        continue
                    offset, size, padded, packed, expected = struct.unpack_from("<QIIII", directory, entry+320)
                    if not (6 <= packed <= padded <= size <= 5611520 and padded == (packed + 2047) & ~2047
                            and offset + padded <= 448243712 and out.tell() + size <= WORLD_SIZE):
                        raise ValueError("Invalid environment block bounds.")
                    data.seek(offset + padded - packed)
                    block = traffic.inflate(data.read(packed), size)
                    if zlib.adler32(block) != expected:
                        raise ValueError("Invalid environment block checksum.")
                    digest.update(block)
                    out.write(block)
                    counts[pool] += 1
        except (zlib.error, UnicodeDecodeError) as exc:
            raise ValueError("Cannot unpack the city geometry. Verify the disc files.") from exc
        if list(counts.values()) != [503, 35] or digest.hexdigest() != WORLD_SHA256:
            raise ValueError("City geometry failed verification.")
        output.replace(_target(game_dir, WORLD))


def overlays_ready(game_dir, *, check_world=True):
    if check_world and world_requested(game_dir):
        world = _target(game_dir, WORLD)
        if not world.is_file() or world.stat().st_size != WORLD_SIZE:
            return False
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
    for rel in BASE_FILES:
        path = _target(game_dir, rel)
        if not path.is_file():
            return False
        digest.update(_file_digest(path))
    return digest.hexdigest() == EXPECTED


def dlc_menu_ready(game_dir):
    menu = _target(game_dir, DLC)
    return menu.is_file() and _file_digest(menu).hex() == dlc.OUTPUT_SHA256


def prepare_dlc_menu(assets, game_dir, path):
    """Create only the add-on menu from a verified installed or staged package."""
    if dlc_menu_ready(game_dir):
        return
    if game_dir.resolve().is_relative_to(assets.resolve()):
        raise ValueError("Overlay output must be outside the source assets.")
    # Pinned Free-For-All, XUIFrontEnd/Scene_CommonDLC.xzp. See xex/package.cpp.
    # The 11-block header precedes one hash table per 170 blocks plus one level 1 table.
    first, size = 16333, 15807551
    data = bytearray()
    with path.open("rb") as stream:
        for block in range(first, first + (size + 4095) // 4096):
            stream.seek((11 + block + block // 170 + 2) * 4096)
            data.extend(stream.read(min(4096, size - len(data))))
    with tempfile.TemporaryDirectory(prefix=".dlc-menu-", dir=game_dir) as work:
        stage = Path(work)
        (stage / MENU).mkdir()
        (stage / DLC).write_bytes(dlc.build(bytes(data), assets))
        if not dlc_menu_ready(stage):
            raise ValueError("Free-For-All menu generation failed verification.")
        menu = _target(game_dir, DLC)
        menu.parent.mkdir(exist_ok=True)
        (stage / DLC).replace(menu)


def prepare_overlays(assets, game_dir):
    """The setup lock protects publication. A failed or interrupted build can be repeated."""
    _prepare_base(assets, game_dir)
    # An absent or damaged add-on must never prevent base setup or play.
    if dlc_menu_ready(game_dir):
        return
    try:
        source = _target(assets, PACKS[2][1])
        verify_file(source, PACKS[2])
    except (OSError, ValueError):
        return
    prepare_dlc_menu(assets, game_dir, source)


def _prepare_base(assets, game_dir):
    if overlays_ready(game_dir, check_world=False):
        return
    if game_dir.resolve().is_relative_to(assets.resolve()):
        raise ValueError("Overlay output must be outside the source assets.")
    for rel in BASE_FILES:
        path = _target(game_dir, rel)
        if path.exists() and not path.is_file():
            raise ValueError(f"Expected a generated file at {path}")
    with tempfile.TemporaryDirectory(prefix=".overlays-", dir=game_dir) as work:
        stage = Path(work)
        # Verify the whole set before replacing any previous generated file.
        (stage / MENU).mkdir()
        packages = menus.build_all(assets)[1]
        for name, data in packages.items():
            path = _target(stage, MENU / name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (stage / TRAFFIC).parent.mkdir()
        (stage / TRAFFIC).write_bytes(traffic.build(assets))
        if not overlays_ready(stage):
            raise ValueError("PC menu or traffic generation failed verification.")
        for rel in BASE_FILES:
            path = _target(game_dir, rel)
            path.parent.mkdir(parents=True, exist_ok=True)
            (stage / rel).replace(path)
