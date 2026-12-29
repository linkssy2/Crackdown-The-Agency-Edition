"""Read the title's own menu images in memory, without running setup."""
import base64
import hashlib
import json
from pathlib import Path
import stat
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from setup_backend import MANIFEST, disc_candidates, local
from disc_import import _check_path, _folder_files, _iso_entries, _verify_manifest
from xui_format import xzp

SCENE = "XUIFrontEnd/Scene.xzp"
IMAGES = {
    "background": "AgencyBuildingRotation.png",
    "logo": "LogoCrackdown.png",
    "button": r"xui-assets-3\middle-menubutton.png",
    "glow": r"xui-assets-3\middle-menubutton-glow.png",
    "header": r"xui-assets-3\pagetitle_button.png",
    "footer": r"xui-assets-3\pagefooter_button.png",
    "action": r"xui-assets-3\button-focus-selected.png",
    "bar": r"xui-assets-3\udated-menubar.png",
}


def _scene_pin():
    try:
        here = Path(__file__).resolve().parent
        if here.name == "launcher" and not MANIFEST.exists():
            # A source checkout may not yet have generated its full disc manifest.
            raw = (here.parent / "tools/native_menu_sources.json").read_bytes()
            if hashlib.sha256(raw).hexdigest() != "0a7f60bfb6d8af23949af24bfd83d901560f01a8e252f4746cba8a584fe4f82a":
                return None
            entry = json.loads(raw)[SCENE]
            return entry["size"], entry["sha256"]
        raw = MANIFEST.read_bytes()
        _verify_manifest(raw)
        return json.loads(raw)[SCENE]
    except (OSError, ValueError, KeyError):
        return None


PIN = _scene_pin()


def _sources(assets):
    if not PIN:
        return
    try:
        local(assets)
        installed = assets / ".installed"
        candidates = [installed] if installed.is_dir() else disc_candidates(assets)
    except (OSError, RuntimeError, ValueError):
        return
    for path in sorted(candidates):
        try:
            info = _check_path(path)
            if stat.S_ISDIR(info.st_mode):
                _, path = next(_folder_files(path, {SCENE: PIN}))
                info = _check_path(path)
            if stat.S_ISREG(info.st_mode):
                yield path, info
        except (OSError, ValueError):
            continue


def signature(assets: Path) -> tuple:
    return tuple((p, s.st_size, s.st_mtime_ns, s.st_ino) for p, s in _sources(assets))


def artwork(assets: Path) -> dict[str, bytes]:
    for path, _ in _sources(assets):
        try:
            size, expected = PIN
            with path.open("rb") as stream:
                if path.suffix.lower() == ".iso":
                    entry = _iso_entries(stream)[SCENE.casefold()]
                    if entry["size"] != size:
                        continue
                    stream.seek(entry["offset"])
                data = stream.read(size)
            if len(data) != size or hashlib.sha256(data).hexdigest() != expected:
                continue
            entries = xzp.parse(data)
            return {key: xzp.get(entries, name) for key, name in IMAGES.items()}
        except (OSError, ValueError, KeyError):
            continue
    return {}


if __name__ == "__main__":
    for key, image in artwork(Path(sys.argv[1])).items():
        print("asset", key, base64.b64encode(image).decode("ascii"))
