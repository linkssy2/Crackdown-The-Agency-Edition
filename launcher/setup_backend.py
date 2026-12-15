"""Private portable setup and RecompLauncher entry point for Crackdown TU6."""
import argparse
from contextlib import contextmanager, nullcontext
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent if HERE.parent.name == "support" else HERE.parent
sys.path.insert(0, str(HERE))
if HERE.name == "launcher":  # Source checkout
    sys.path.insert(0, str(ROOT / "tools"))
from disc_import import MANIFEST_SHA256, import_disc, xdvdfs
from game_files import PACKS, asset_directory, launch_environment, verify_assets, verify_file

MANIFEST = HERE / "disc-manifest.json" if HERE.name == "payload" else ROOT / "out/launcher/disc-manifest.json"
READY = ".crackdown-ready-v3.json"
LEGACY_READY = ".crackdown-ready.json"
WINDOWS = os.name == "nt"


class WrongInput(ValueError):
    def __init__(self, key, reason):
        super().__init__(f"wrong-input {key} {reason}")


def local(path):
    if path.resolve() != path.absolute() or getattr(path, "is_junction", lambda: False)():
        raise ValueError(f"Refusing a redirected installation path at {path}")
    return path


@contextmanager
def exclusive(root):
    if not WINDOWS:
        import fcntl
        with local(root / ".launcher.lock").open("a") as file:
            try:
                fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise ValueError("Crackdown or setup is already running.") from None
            yield (file.fileno(),)
        return
    import ctypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = ctypes.c_void_p
    handle = ctypes.c_void_p(kernel.CreateMutexW(None, False, r"Local\XEXRecomp.Crackdown.TestLaunch"))
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        if kernel.WaitForSingleObject(handle, 0) not in (0, 128):
            raise ValueError("Crackdown or setup is already running.")
        try:
            tasklist = Path(os.environ["SystemRoot"]) / "System32/tasklist.exe"
            listing = subprocess.check_output([tasklist, "/FI", "IMAGENAME eq Crackdown.exe", "/FO", "CSV", "/NH"],
                                              creationflags=subprocess.CREATE_NO_WINDOW)
            if b'"crackdown.exe"' in listing.lower():
                raise ValueError("Close the running game before continuing.")
            yield ()
        finally:
            kernel.ReleaseMutex(handle)
    finally:
        kernel.CloseHandle(handle)


def find_disc(assets):
    candidates = [p for p in assets.iterdir() if not p.name.startswith(".") and
                  ((p.is_file() and p.suffix.lower() == ".iso") or
                   (p.is_dir() and any(x.name.lower() == "default.xex" for x in p.iterdir())))]
    if len(candidates) != 1:
        raise WrongInput("game", "Select one supported ISO or extracted game folder, or put one in assets.")
    return candidates[0]


def package_file(key, selected, pack, locations):
    label, name, size, _ = pack
    if selected:
        try:
            verify_file(local(selected), pack)
        except (ValueError, OSError) as error:
            raise WrongInput(key, f"Select the supported raw {label} file ({Path(name).name}).") from error
        return selected
    for directory in locations:
        if not directory.is_dir():
            continue
        for path in (directory / name, directory / Path(name).name, *directory.iterdir()):
            if path.is_file() and path.stat().st_size == size:
                try:
                    verify_file(local(path), pack)
                    return path
                except ValueError:
                    continue
    raise WrongInput(key, f"Select the raw {label} file or place it in assets.")


def prepare_runtime(root, assets, marker, say, log):
    from build_game import build_guest
    from overlays import prepare_overlays
    previous = {}
    if marker.is_file():
        try:
            saved = json.loads(marker.read_text(encoding="utf-8"))
            if isinstance(saved, dict) and saved.get("format") == 3 and saved.get("disc") == MANIFEST_SHA256:
                previous = saved.get("build")
        except ValueError:
            pass  # A corrupt marker is repaired only after all inputs have passed verification.
    game = local(root / "game") if WINDOWS else root
    say("progress 0.955 Preparing menus and traffic")
    prepare_overlays(assets, game)
    build = build_guest(assets, game, say, previous, log)
    return build, build is previous


def install(root, args, say, log=None):
    assets = local(root / "assets")
    assets.mkdir(exist_ok=True)
    if WINDOWS and (root / "game/assets").exists():
        raise ValueError("Move the extra game/assets directory aside.")
    target = local(assets / ".installed")
    if target.exists() and not (target / "default.xex").is_file():
        raise ValueError("Incomplete assets/.installed directory. Move it aside and prepare again.")
    if not target.exists() and (assets / "default.xex").is_file():
        target = assets
    # Reuse a complete sibling install without touching it. New sources stay local.
    adjacent = local(asset_directory(assets))
    if not target.exists() and adjacent != assets and (
            (args.game and args.game.resolve() == adjacent) or
            (not args.game and all(p.name in ("SETUP.txt", READY, LEGACY_READY) for p in assets.iterdir()))):
        verify_assets(adjacent, PACKS)
        target = adjacent
    existing = target.is_dir()
    source = args.game or (target if existing else find_disc(assets))
    locations = [target, assets]
    if source.is_dir():
        locations.append(source)
    say("progress 0.010 Checking Title Update 6 and both packs")
    files = [(package_file(key, selected, pack, locations), pack)
             for (key, selected), pack in zip((("update", args.tu), ("dlc1", args.dlc1),
                                                ("dlc2", args.dlc2)), PACKS[1:])]
    marker = local(assets / READY)
    with tempfile.TemporaryDirectory(prefix=".setup-", dir=assets) as tmp:
        stage = Path(tmp)
        def check(path, destination=None):
            try:
                import_disc(path, MANIFEST, destination,
                            lambda fraction, msg: say(f"progress {0.05 + 0.88 * fraction:.3f} {msg}"))
            except (ValueError, FileNotFoundError, NotADirectoryError) as error:
                raise WrongInput("game", error) from error
        if existing and source.resolve() != target.resolve():
            check(source)
            say("progress 0.940 Checking the existing disc files")
            import_disc(target, MANIFEST)
        else:
            check(target if existing else source, None if existing else stage)
        say("progress 0.950 Verifying installation")
        for path, pack in files:
            dest = local(target / pack[1])
            if existing and dest.exists():
                verify_file(dest, pack)
                continue
            copy = stage / pack[1]
            copy.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, copy)
            verify_file(copy, pack)
            if existing:
                dest.parent.mkdir(parents=True, exist_ok=True)
                xdvdfs.publish_noreplace(copy, dest)
        verify_assets(target if existing else stage, PACKS)
        if not existing:
            xdvdfs.publish_noreplace(stage, target)
        build, reused = prepare_runtime(root, target, marker, say, log)
        # Publish readiness only after all local transformations and linking succeed.
        with tempfile.NamedTemporaryFile(dir=assets, mode="w", delete=False) as temp:
            json.dump({"disc": MANIFEST_SHA256, "format": 3, "directory": target.name, "build": build}, temp)
        try:
            os.replace(temp.name, marker)
        finally:
            Path(temp.name).unlink(missing_ok=True)
    say("progress 1.000 Already built" if reused else "progress 1.000 Game files ready")


def launch(root, dry_run, fds):
    if WINDOWS:
        marker = local(root / "assets" / READY)
        if not marker.is_file() or not marker.stat().st_size:
            raise ValueError("Select Prepare files to build the game for this version.")
        directory = local(root / "game")
        for name in ("Crackdown.exe", "Crackdown.update.dll", "dxcompiler.dll", "dxil.dll",
                     "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll"):
            file = local(directory / name)
            if not file.is_file() or not file.stat().st_size:
                raise ValueError(f"Restore the runtime file {file}")
        if (directory / "assets").exists():
            raise ValueError("Move the extra game/assets directory aside.")
        for name in ("hdd7", "hdd7/profile.bin", "settings.toml"):
            file = local(directory / name)
            if file.is_file() and file.stat().st_nlink > 1:
                raise ValueError(f"Refusing redirected data at {file}")
        assets = local(root / "assets")
        verify_assets(local(asset_directory(assets)), PACKS)
        command = [str(directory / "Crackdown.exe"), "--instance", "7"]
        env = launch_environment()
    else:
        sys.path.insert(0, str(ROOT / "linux"))
        import launcher
        directory, command, env = launcher.prepare(root, argparse.Namespace(instance=7, diagnostic=False))
        launcher.ensure_menus(root, directory, repair=not dry_run)
    if dry_run:
        print(json.dumps(command))
        return 0
    return subprocess.call(command, cwd=directory, env=env, pass_fds=fds)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--recomplauncher", action="store_true")
    actions = parser.add_subparsers(dest="action", required=True)
    prepare = actions.add_parser("prepare")
    prepare.add_argument("--diagnostic", action="store_true")
    prepare.add_argument("--game", "--iso", "--game-folder", type=Path)
    for key in ("tu", "dlc1", "dlc2"):
        prepare.add_argument("--" + key, type=Path)
    actions.add_parser("launch").add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    if args.recomplauncher:
        os.environ["RECOMPLAUNCHER"] = "1"
    root = args.root.resolve(strict=True)
    with exclusive(root) as fds:
        if args.action == "launch":
            return launch(root, args.dry_run, fds)
        output = nullcontext()
        if args.diagnostic:
            logs = local(root / "launcher/logs")
            logs.mkdir(parents=True, exist_ok=True)
            path = local(logs / "prepare.log")
            if path.exists() and (not path.is_file() or path.stat().st_nlink != 1):
                raise ValueError("Choose an installation with a separate preparation log.")
            output = path.open("w", encoding="utf-8")
        with output as log:
            def say(line):
                print(line, flush=True)
                if log:
                    print(line, file=log, flush=True)
            try:
                install(root, args, say, log)
            except (OSError, ValueError) as error:
                say(" ".join(str(error).splitlines()))
                return 1
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
