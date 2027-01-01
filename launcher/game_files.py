"""Pinned files and launch defaults for the private TU6 build."""
import hashlib
import os
from pathlib import Path

PACKS = (
    ("Disc executable", "default.xex", 14270464, "7aaa7a8920d1c3c737e58cf583debafe6013be0a96bec3ec136e5de7e3377e5a"),
    ("Title Update 6", "title-update/596F9615/TU_16L61US_0000004000000.00000000001G1", 2453504,
     "3c544a9815aef625e4f79b49998b7a8454a37b52b8854c94568fa1ad7bee28a1"),
    ("Free-For-All", "dlc-packages/4D5307DC/00000002/AA10729E62721B4EAF674486684E31CD9B94AC4F4D", 92962816,
     "1764e9e8f3444d601e052d802aa1fce0512a15e2c3a9c2ce4add9f9659082e5d"),
    ("Four-Play", "dlc-packages/4D5307DC/00000002/E4DDBC100F97B6954B84E82ED807E79B5A4314C04D", 9089024,
     "110996deb33de3eac903785aaf0773c3316592eace0391f546a146fa8048687e"),
)
CONTENT = ("global.dff", "fullcity.dff", "fullcity_0100_EnvironmentBlocks.dff",
           "Streaming/global.resblock", "Streaming/fullcity.resblock",
           "Streaming/fullcity_0100_EnvironmentBlocks.resblock", "XUIFrontEnd/Scene.xzp", "crowd/crowdConcat.ccf")
FLAGS = dict(XEX_DIAGNOSTICS="0", XEX_LANE_VERTEX_REUSE="0", XEX_TILED_BATCH="0", XEX_RENDER_COMBINED="1",
             XEX_FULL_SCREEN_WORLD="1", XEX_FULL_HEIGHT_WORLD="1", XEX_WORLD_RESOLVE_PAIR="1",
             XEX_BATCH_VERTEX_COPIES="ahead", XEX_STATIC_MESH="1", XEX_STATIC_SHADOW="0", XEX_SMALL_CITY="wide")


def managed():
    return os.environ.get("RECOMPLAUNCHER") == "1" or bool(os.environ.get("RECOMPLAUNCHER_DATA"))


def data_root(root):
    """Keep a manager's writable state separate from the replaceable program files."""
    value = os.environ.get("RECOMPLAUNCHER_DATA")
    if not value and os.name != "nt":
        value = os.environ.get("CRACKDOWN_DATA")
    if not value:
        return root
    data = Path(value)
    if (not data.is_absolute() or data == data.parent or data.resolve() != data or
            root.is_relative_to(data) or any(data.is_relative_to(root / name)
            for name in ("assets", "game", "support", "compiler", "payload", "linux", "lib"))):
        raise ValueError("Choose a separate, absolute Crackdown data folder without redirects.")
    return data


def asset_directory(assets):
    if (assets / "SETUP.txt").is_file() and not (assets / "default.xex").is_file() and not (assets / ".installed").exists():
        parent = assets.parent.parent / "assets"
        if (parent / "default.xex").is_file() or (parent / ".installed/default.xex").is_file():
            assets = parent
    return assets / ".installed" if (assets / ".installed").is_dir() else assets


def launch_environment():
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("XEX_", "REXLIVELESS_"))}
    env.update(FLAGS)
    for key in ("SDL_AUDIO_DRIVER", "SDL_AUDIODRIVER"):
        if env.get(key, "").lower() == "dummy":
            del env[key]
    return env


def verify_stream(stream, pack, file, output=None):
    name, _, size, expected = pack
    digest = hashlib.sha256()
    count = 0
    for chunk in iter(lambda: stream.read(1 << 20), b""):
        count += len(chunk)
        if count > size:
            raise ValueError(f"Restore {name} at {file}")
        digest.update(chunk)
        if output is not None:
            output.write(chunk)
    if count != size or digest.hexdigest() != expected:
        raise ValueError(f"{name} failed the SHA-256 check. Restore {file}")


def verify_file(file, pack):
    name, _, size, _ = pack
    if not file.is_file() or file.stat().st_size != size:
        raise ValueError(f"Restore {name} at {file}")
    with file.open("rb") as stream:
        verify_stream(stream, pack, file)


def verify_assets(assets, packs=PACKS[:2]):
    """Base play requires the disc and TU6. Check add-ons separately when requested."""
    for pack in packs:
        verify_file(assets / pack[1], pack)
    for relative in CONTENT:
        file = assets / relative
        if not file.is_file() or not file.stat().st_size:
            raise ValueError(f"Missing game file {file}")
