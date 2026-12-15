#!/usr/bin/env python3
"""Linux frontend for a prepared, private Crackdown installation."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

TITLE = "Crackdown: The Agency Edition"
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
GUESTS = ("Crackdown.so", "Crackdown.update.so")
LIBRARIES = ("lib/libdxcompiler.so", "lib/libavcodec.so.62", "lib/libavutil.so.60",
             "lib/libFAudio.so.0", "lib/libstb.so.0", "lib/libSDL2-2.0.so.0")
sys.path.insert(0, str(ROOT / ("payload" if (ROOT / "payload").is_dir() else "launcher")))
from game_files import CONTENT, PACKS, asset_directory, launch_environment, verify_assets  # noqa: E402


def prepare(root, options):
    instance = options.instance
    directory = root if (root / "Crackdown").is_file() else root / "out/build/linux-native"
    host = directory / "Crackdown"
    slot = "hdd" if instance == 1 else f"hdd{instance}"
    # Run only within the dedicated Linux tree. Avoid reusing a redirected Windows save or settings file.
    if directory.resolve() != directory:
        raise ValueError("Use a dedicated writable Linux runtime directory.")
    for name in (slot, "settings.toml"):
        file = directory / name
        if file.is_symlink() or (file.is_file() and file.stat().st_nlink > 1):
            raise ValueError(f"Refusing redirected local data at {file}")
    if not host.is_file() or not host.stat().st_size:
        raise ValueError(f"Install the Linux runtime at {host}")
    if not os.access(directory, os.W_OK):
        raise ValueError(f"The Linux runtime must be writable. Check {directory}")
    if not os.access(host, os.X_OK):
        raise ValueError(f"Enable execute permission for {host}")
    env = launch_environment()
    env["XEX_DIAGNOSTICS"] = "1" if options.diagnostic else "0"
    if options.diagnostic:
        env["XEX_HITCH_TRACE"] = "1"
    command = [str(host), "--instance", str(instance)]
    if directory == root:
        ready = root / "assets/.crackdown-ready-v3.json"
        if not ready.is_file() or ready.is_symlink() or not ready.stat().st_size:
            raise ValueError("Choose Prepare from assets to build this version from the disc, Title Update 6 and both packs.")
        module = root / "Crackdown.update.so"
        if not module.is_file() or not module.stat().st_size:
            raise ValueError("Choose Prepare from assets to rebuild Crackdown.update.so.")
    for name in LIBRARIES if directory == root else (*GUESTS, *LIBRARIES):
        file = directory / name
        if not file.is_file() or not file.stat().st_size:
            raise ValueError(f"Restore the staged runtime file {file}")
    assets = next((base / "assets" for base in (directory, *directory.parents[:5])
                   if (base / "assets").is_dir()), root / "assets")
    if assets.parent not in (root, root.parent):
        raise ValueError(f"An extra assets folder at {assets} masks the installation.")
    verify_assets(asset_directory(assets), PACKS)
    return directory, command, env


def ensure_menus(root, directory, *, repair):
    if directory != root:  # Development builds manage their own overlays.
        return
    try:
        from overlays import overlays_ready, prepare_overlays
    except ImportError as error:
        raise ValueError("Restore the payload folder from the Linux archive, then try again.") from error
    if repair:
        # Only called under the launch lock. Never overwrite disc or save data.
        prepare_overlays(asset_directory(root / "assets"), directory)
    elif not overlays_ready(directory):
        raise ValueError("PC menus or traffic files need repair. Choose Game files → Prepare from assets.")


def launch(root, options):
    import fcntl
    directory, command, env = prepare(root, options)
    with (directory / ".launcher.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise ValueError("This Linux runtime is already running.") from None
        ensure_menus(root, directory, repair=True)
        return subprocess.call(command, cwd=directory, env=env, pass_fds=(lock.fileno(),))


def main():
    parser = argparse.ArgumentParser(description=TITLE)
    parser.add_argument("--instance", type=int, choices=range(1, 9))
    parser.add_argument("--diagnostic", action="store_true", help="Save logs and trace hitches for this run only")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--play", action="store_true", help="Start without the launcher window")
    action.add_argument("--check", action="store_true", help="Verify runtime and game files without launching")
    action.add_argument("--dry-run", action="store_true", help="Check files and preview the command")
    args = parser.parse_args()
    prefs = ROOT / "linux-launcher.json"
    try:
        saved = json.loads(prefs.read_text())
        if not isinstance(saved, dict):
            saved = {}
    except (OSError, ValueError):
        saved = {}
    slot = saved.get("instance")
    args.instance = args.instance or (slot if type(slot) is int and 1 <= slot <= 8 else 7)
    if args.check or args.dry_run:
        directory, command, _ = prepare(ROOT, args)
        ensure_menus(ROOT, directory, repair=False)
        print("Verified native Linux runtime files, base files, TU6 and both DLC packs.")
        if args.dry_run:
            print(f"cd {shlex.quote(str(directory))} && {shlex.join(command)}")
        return 0
    if args.play:
        return launch(ROOT, args)
    try:
        from frontend import show
    except (ImportError, ValueError) as error:
        raise ValueError(f"Install PyGObject and GTK 3 or use --play. {error}") from error
    return show(ROOT, args, prefs, saved, prepare, launch)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
