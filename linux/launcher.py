#!/usr/bin/env python3
"""Linux frontend for a prepared, private Crackdown installation."""
import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

TITLE = "Crackdown: The Agency Edition"
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
GUESTS = ("Crackdown.so", "Crackdown.update.so")
RENDERERS = ("vulkan", "d3d12", "d3d11")
WINDOWS_FILES = ("support/payload/python/python.exe", "support/payload/python/python312.dll",
                 "support/payload/setup_backend.py", "game/Crackdown.exe", "game/dxcompiler.dll", "game/dxil.dll",
                 "game/avcodec-62.dll", "game/avutil-60.dll", "game/swresample-6.dll")
LIBRARIES = ("lib/libdxcompiler.so", "lib/libavcodec.so.62", "lib/libavutil.so.60",
             "lib/libFAudio.so.0", "lib/libstb.so.0", "lib/libSDL2-2.0.so.0")
PAYLOAD = ROOT / ("payload" if (ROOT / "payload").is_dir() else "launcher")
sys.path[:0] = [str(HERE), str(PAYLOAD)]
from game_files import CONTENT, PACKS, asset_directory, data_root, launch_environment, managed, verify_assets  # noqa: E402


def native_only():
    return managed() or os.getenv("CRACKDOWN_APPIMAGE") == "1"


def runtime_root(root):
    if native_only() or (root / "Crackdown").is_file() or (root / "payload").is_dir():
        return root
    return root / "out/build/linux-native"


def saved_preferences(root):
    try:
        saved = json.loads((data_root(root) / "linux-launcher.json").read_text())
    except (OSError, ValueError):
        return {}
    if not isinstance(saved, dict):
        return {}
    if type(saved.get("skip_intro")) is not bool:
        saved.pop("skip_intro", None)
    return saved


def native_skip_intro(root):
    # Match the host's top-level boolean on first display, including on Python 3.10.
    directory = data_root(runtime_root(root))
    path = directory / "settings.toml"
    try:
        if path.is_file() and path.resolve() == path and path.stat().st_nlink == 1:
            with path.open(encoding="utf-8") as settings:
                for line in settings:
                    if line.lstrip().startswith("["):
                        break
                    key, _, value = line.partition("=")
                    if key.strip() == "skip_intro":
                        return value.partition("#")[0].strip() != "false"
    except (OSError, ValueError):
        pass
    return True


def installed_proton():
    specified = os.environ.get("PROTONPATH")
    if specified:
        candidates = [Path(specified).expanduser()]
    else:
        home = Path.home()
        steam_roots = [home / ".local/share/Steam", home / ".steam/root"]
        if os.environ.get("STEAM_COMPAT_CLIENT_INSTALL_PATH"):
            steam_roots.insert(0, Path(os.environ["STEAM_COMPAT_CLIENT_INSTALL_PATH"]))
        candidates = []
        for steam in steam_roots:
            common = steam / "steamapps/common"
            candidates.append(common / "Proton - Experimental")
            candidates.extend(sorted(common.glob("Proton *"), reverse=True))
            candidates.extend(sorted((steam / "compatibilitytools.d").glob("*"), reverse=True))
    for directory in candidates:
        script = directory / "proton"
        if directory.is_absolute() and script.is_file() and os.access(script, os.X_OK):
            return directory.resolve()
    raise ValueError("Install a Proton compatibility tool or set PROTONPATH to its installation directory.")


def prepare_proton(root, options, skip_intro):
    override = os.environ.get("UMU_RUN")
    runner = override or shutil.which("umu-run")
    if not runner or not Path(runner).is_absolute() or not Path(runner).is_file() or not os.access(runner, os.X_OK):
        raise ValueError("Install umu-run or set UMU_RUN to its absolute executable path.")
    proton = installed_proton()
    windows = (root / Path(os.environ.get("CRACKDOWN_WINDOWS_ROOT") or "windows").expanduser()).absolute()
    prefix = root / ".proton-prefix"
    if (windows != windows.resolve() or windows == root or windows in root.parents or
            any(windows.is_relative_to(root / name) for name in
                ("assets", ".proton-prefix", "hdd", *(f"hdd{i}" for i in range(2, 9))))):
        raise ValueError("Set CRACKDOWN_WINDOWS_ROOT to a separate extracted Windows package directory.")
    if prefix.resolve() != prefix or (prefix.exists() and not prefix.is_dir()):
        raise ValueError(f"The isolated Proton prefix must be a local directory at {prefix}")
    for name in WINDOWS_FILES:
        file = windows / name
        if file.resolve() != file or not file.is_file() or not file.stat().st_size:
            raise ValueError(f"Extract the matching Windows package at {windows} or set CRACKDOWN_WINDOWS_ROOT. Missing or redirected {name}.")
    if (windows / "support/payload/setup_backend.py").read_bytes() != (PAYLOAD / "setup_backend.py").read_bytes():
        raise ValueError("The Windows setup helper differs from this release. Extract the matching Windows package.")
    for directory in (root, prefix, windows, windows / "game", windows / "assets"):
        if directory.exists() and (directory.resolve() != directory or not directory.is_dir() or
                                   not os.access(directory, os.W_OK | os.X_OK)):
            raise ValueError(f"The Proton setup needs a writable directory at {directory}")
    env = launch_environment()
    env.update(WINEPREFIX=str(prefix), PROTONPATH=str(proton), UMU_RUNTIME_UPDATE="0")
    command = [str(runner), str(windows / "support/payload/python/python.exe"), "-B", "support/payload/setup_backend.py",
               "deck", "--renderer", options.renderer, "--instance", str(options.instance)]
    if skip_intro is not None:
        command.append("--skip-intro" if skip_intro else "--no-skip-intro")
    if options.diagnostic:
        command.append("--diagnostic")
    return windows, command, env


def proton_status(windows):
    for name in ("assets/.crackdown-ready-v3.json", "game/Crackdown.update.dll"):
        file = windows / name
        if file.resolve() != file or not file.is_file() or not file.stat().st_size:
            return "Windows game preparation pending. Play starts setup in the Windows package."
    return "Windows game module present. Play verifies the Windows game files."


def manage_mod(root, options, action, report):
    if getattr(options, "renderer", "vulkan") != "vulkan":
        return "unavailable|For Proton, open Mods in the Windows companion launcher."
    if not (root / "payload/mods.py").is_file():
        return "unavailable|Restore the payload folder from the Linux archive."
    import mods
    return mods.perform(root, action, report)


def prepare(root, options):
    renderer = getattr(options, "renderer", "vulkan")
    if renderer not in RENDERERS:
        raise ValueError(f"Unknown renderer {renderer}")
    if renderer != "vulkan" and native_only():
        raise ValueError("Select native Vulkan for RecompLauncher and AppImage installations.")
    skip_intro = (options.skip_intro if hasattr(options, "skip_intro")
                  else saved_preferences(root).get("skip_intro"))
    if renderer != "vulkan":
        return prepare_proton(root, options, skip_intro)
    instance = options.instance
    runtime = runtime_root(root)
    directory = data_root(runtime)
    host = runtime / "Crackdown"
    slot = "hdd" if instance == 1 else f"hdd{instance}"
    # Run only within the dedicated Linux tree. Avoid reusing a redirected Windows save or settings file.
    if directory.resolve() != directory or runtime.resolve() != runtime:
        raise ValueError("Use a dedicated writable Linux runtime directory.")
    for name in (slot, slot + "/profile.bin", "settings.toml", "logs", "cache"):
        file = directory / name
        if file.resolve() != file or (file.is_file() and file.stat().st_nlink > 1):
            raise ValueError(f"Refusing redirected local data at {file}")
    if not host.is_file() or not host.stat().st_size:
        raise ValueError(f"Install the Linux runtime at {host}")
    if not os.access(host, os.X_OK):
        raise ValueError(f"Enable execute permission for {host}")
    env = launch_environment()
    for key in ("RECOMPLAUNCHER_DATA", "CRACKDOWN_DATA"):
        if env.get(key):
            env[key] = str(directory)
            break
    if skip_intro is not None:
        env["XEX_SKIP_INTRO"] = "1" if skip_intro else "0"
    env["XEX_DIAGNOSTICS"] = "1" if options.diagnostic else "0"
    command = [str(host), "--instance", str(instance)]
    if runtime == root:
        ready = directory / "assets/.crackdown-ready-v3.json"
        if ((directory / "support/.prepare-required").exists() or not ready.is_file() or
                ready.resolve() != ready or not ready.stat().st_size):
            raise ValueError("Choose Prepare from assets to build this version from the disc, Title Update 6 and both packs.")
        module = directory / "Crackdown.update.so"
        if not module.is_file() or module.resolve() != module or not module.stat().st_size:
            raise ValueError("Choose Prepare from assets to rebuild Crackdown.update.so.")
        if native_only() or directory != root:
            from setup_backend import prepared_build
            if not prepared_build(root):
                raise ValueError("Choose Prepare from assets to rebuild the game for this version.")
    if not os.access(directory, os.W_OK):
        raise ValueError(f"The Linux runtime directory must be writable. Check {directory}")
    for name in LIBRARIES if runtime == root else (*GUESTS, *LIBRARIES):
        file = runtime / name
        if not file.is_file() or not file.stat().st_size:
            raise ValueError(f"Restore the staged runtime file {file}")
    if os.getenv("RECOMPLAUNCHER_DATA") or os.getenv("CRACKDOWN_DATA") or directory != runtime:
        assets = directory / "assets/.installed"
        if assets.resolve() != assets or not assets.is_dir():
            raise ValueError("Choose Prepare from assets to restore this installation's game files.")
    else:
        assets = next((base / "assets" for base in (directory, *directory.parents[:5])
                       if (base / "assets").is_dir()), root / "assets")
        if assets.parent not in (root, root.parent):
            raise ValueError(f"An extra assets folder at {assets} masks the installation.")
        assets = asset_directory(assets)
    verify_assets(assets, PACKS)
    return directory, command, env


def ensure_menus(root, directory, *, repair):
    if runtime_root(root) != root:  # Development builds manage their own overlays.
        return
    try:
        from overlays import overlays_ready, prepare_overlays
    except ImportError as error:
        raise ValueError("Restore the payload folder from the Linux archive, then try again.") from error
    if repair:
        # Only called under the launch lock. Never overwrite disc or save data.
        prepare_overlays(asset_directory(directory / "assets"), directory)
    elif not overlays_ready(directory):
        raise ValueError("PC menus or traffic files need repair. Choose Game files → Prepare from assets.")


def launch(root, options):
    from setup_backend import exclusive
    native = getattr(options, "renderer", "vulkan") == "vulkan"
    with exclusive(root) as fds:
        directory, command, env = prepare(root, options)
        if native:
            ensure_menus(root, directory, repair=True)
        return subprocess.call(command, cwd=directory, env=env, pass_fds=fds)


def main():
    parser = argparse.ArgumentParser(description=TITLE)
    parser.add_argument("--instance", type=int, choices=range(1, 9))
    parser.add_argument("--renderer", choices=RENDERERS, help="Native Vulkan or Direct3D 12/11 via Proton")
    parser.add_argument("--diagnostic", action="store_true", help="Save logs for this run only")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--play", action="store_true", help="Start without the launcher window")
    action.add_argument("--check", action="store_true", help="Verify runtime and game files without launching")
    action.add_argument("--dry-run", action="store_true", help="Check files and preview the command")
    args = parser.parse_args()
    prefs = data_root(ROOT) / "linux-launcher.json"
    saved = saved_preferences(ROOT)
    args.skip_intro = saved.get("skip_intro")
    slot = saved.get("instance")
    args.instance = args.instance or (slot if type(slot) is int and 1 <= slot <= 8 else 7)
    renderer = saved.get("renderer")
    args.renderer = args.renderer or (renderer if not native_only() and renderer in RENDERERS else "vulkan")
    if native_only() and args.renderer != "vulkan":
        parser.error("RecompLauncher and AppImage installations use native Vulkan.")
    if args.check or args.dry_run:
        directory, command, env = prepare(ROOT, args)
        assignments = []
        if args.renderer == "vulkan":
            ensure_menus(ROOT, directory, repair=False)
            print("Verified native Linux runtime files, base files, TU6 and both DLC packs.")
            if "XEX_SKIP_INTRO" in env:
                assignments = ["env", f"XEX_SKIP_INTRO={env['XEX_SKIP_INTRO']}"]
        else:
            print(f"Found umu-run, Proton and the Windows companion. {proton_status(directory)}")
            assignments = ["env", *(f"{name}={env[name]}" for name in ("WINEPREFIX", "PROTONPATH", "UMU_RUNTIME_UPDATE"))]
        if args.dry_run:
            print(f"cd {shlex.quote(str(directory))} && {shlex.join(assignments + command)}")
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
