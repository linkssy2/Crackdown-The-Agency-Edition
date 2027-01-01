"""Private portable setup and RecompLauncher entry point for Crackdown TU6."""
import argparse
from contextlib import closing, contextmanager, nullcontext
from functools import partial
import json
import lzma
import os
from pathlib import Path, PureWindowsPath
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent if HERE.parent.name == "support" else HERE.parent
sys.path.insert(0, str(HERE))
if HERE.name == "launcher":  # Source checkout
    sys.path.insert(0, str(ROOT / "tools"))
from disc_import import MANIFEST_SHA256, import_disc, xdvdfs
from game_files import PACKS, asset_directory, data_root, launch_environment, managed, verify_assets, verify_file, verify_stream

MANIFEST = HERE / "disc-manifest.json" if HERE.name == "payload" else ROOT / "out/launcher/disc-manifest.json"
READY = ".crackdown-ready-v3.json"
LEGACY_READY = ".crackdown-ready.json"
PENDING = "support/.prepare-required"
WINDOWS = os.name == "nt"
DLC_KEYS = ("dlc1", "dlc2")


class WrongInput(ValueError):
    def __init__(self, key, reason):
        super().__init__(f"wrong-input {key} {reason}")


def local(path):
    if path.resolve() != path.absolute() or getattr(path, "is_junction", lambda: False)():
        raise ValueError(f"Refusing a redirected installation path at {path}")
    return path


def game_running(kernel):
    # Toolhelp is available under Proton regardless of tasklist.exe's output format.
    import ctypes
    from ctypes import wintypes
    class ProcessEntry(ctypes.Structure):
        _fields_ = [("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("pid", wintypes.DWORD),
                    ("heap", ctypes.c_size_t), ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
                    ("parent", wintypes.DWORD), ("priority", wintypes.LONG), ("flags", wintypes.DWORD),
                    ("exe", wintypes.WCHAR * 260)]
    kernel.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    snapshot = wintypes.HANDLE(kernel.CreateToolhelp32Snapshot(2, 0))  # TH32CS_SNAPPROCESS
    if snapshot.value == ctypes.c_void_p(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        process = ProcessEntry()
        process.size = ctypes.sizeof(process)
        available = kernel.Process32FirstW(snapshot, ctypes.byref(process))
        while available:
            if process.exe.casefold() == "crackdown.exe":
                return True
            available = kernel.Process32NextW(snapshot, ctypes.byref(process))
        if ctypes.get_last_error() != 18:  # ERROR_NO_MORE_FILES
            raise ctypes.WinError(ctypes.get_last_error())
        return False
    finally:
        kernel.CloseHandle(snapshot)


@contextmanager
def exclusive(root):
    root = data_root(root)
    root.mkdir(parents=True, exist_ok=True)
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
            if game_running(kernel):
                raise ValueError("Close the running game before continuing.")
            # Steam and umu can run different Wine servers. Also lock this installation on disk.
            import msvcrt
            with local(root / ".launcher.lock").open("a+b") as lock:
                lock.seek(0)
                try:
                    msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
                except OSError as error:
                    raise ValueError("Cannot lock this installation. Close other launchers or game sessions.") from error
                yield ()  # Closing the file releases the lock, including on startup failure.
        finally:
            kernel.ReleaseMutex(handle)
    finally:
        kernel.CloseHandle(handle)


def disc_candidates(assets):
    if (assets / "default.xex").is_file():
        return [assets]
    return [p for p in assets.iterdir() if not p.name.startswith(".") and
            ((p.is_file() and p.suffix.lower() == ".iso") or
             (p.is_dir() and any(x.name.lower() == "default.xex" for x in p.iterdir())))]


def find_disc(assets):
    candidates = disc_candidates(assets)
    if len(candidates) != 1:
        raise WrongInput("game", "Select one supported ISO or extracted game folder, or put one in assets.")
    return candidates[0]


ARCHIVES = (".zip", ".rar")
ARCHIVE_ERRORS = (ValueError, RuntimeError, EOFError, zipfile.BadZipFile, zlib.error, lzma.LZMAError)


def package_candidates(pack, locations):
    _, name, size, _ = pack
    seen = set()
    for directory in dict.fromkeys(locations):
        if not directory.is_dir():
            continue
        named = (directory / name, directory / Path(name).name)
        for path in (*named, *directory.iterdir()):
            if path not in seen:
                seen.add(path)
                if ((path in named and path.exists()) or
                        (path.is_file() and (path.suffix.lower() in ARCHIVES or path.stat().st_size == size))):
                    yield path


def archive_entries(path):
    if path.suffix.lower() == ".rar":
        from rar_reader import rar_entries
        yield from rar_entries(path)
        return
    with zipfile.ZipFile(path) as archive:
        for member in archive.infolist():
            kind = stat.S_IFMT(member.external_attr >> 16) if member.create_system == 3 else 0
            regular = not member.is_dir() and not member.flag_bits & 1 and kind in (0, stat.S_IFREG)
            yield member.filename, member.file_size, regular, partial(archive.open, member)


def archive_candidates(path, pack):
    # An entry name is only a hint for invalid-input reporting, never an output path.
    basename = Path(pack[1]).name.casefold()
    for index, (name, size, regular, open_member) in enumerate(archive_entries(local(path))):
        name = PureWindowsPath(name)
        if size == pack[2] or name.name.casefold() == basename:
            valid = size == pack[2] and regular and name.name and not name.anchor and ".." not in name.parts
            yield index, open_member if valid else None


def checked_packages(paths, pack):
    """Yield a verified (file, member index) or None for a relevant but invalid input."""
    for path in paths:
        try:
            if path.suffix.lower() not in ARCHIVES:
                verify_file(local(path), pack)
                yield path, None
                continue
            with closing(archive_candidates(path, pack)) as entries:
                for index, open_member in entries:
                    if not open_member:
                        yield None
                        continue
                    try:
                        with open_member() as stream:
                            verify_stream(stream, pack, path)
                    except (*ARCHIVE_ERRORS, OSError):
                        yield None
                    else:
                        yield path, index
        except (*ARCHIVE_ERRORS, OSError):
            yield None


def package_file(key, selected, pack, locations):
    paths = [selected] if selected else package_candidates(pack, locations)
    for match in checked_packages(paths, pack):
        if match:
            return match
    label, name, _, _ = pack
    raise WrongInput(key, f"Select the supported raw {label} file ({Path(name).name}) or put its ZIP or RAR in assets.")


def copy_package(path, index, pack, destination):
    if index is None:
        shutil.copyfile(local(path), destination)
        return
    with closing(archive_candidates(path, pack)) as entries:
        try:
            for number, open_member in entries:
                if number == index and open_member:
                    with open_member() as stream, destination.open("xb") as output:
                        verify_stream(stream, pack, path, output)
                    return
        except ARCHIVE_ERRORS as error:
            raise ValueError(f"Could not read {pack[0]} from {path}. {error}") from error
    raise ValueError(f"{path} changed during setup. Check {pack[0]} and retry.")


def saved_build(marker):
    if marker.is_file():
        try:
            saved = json.loads(marker.read_text(encoding="utf-8"))
            if isinstance(saved, dict) and saved.get("format") == 3 and saved.get("disc") == MANIFEST_SHA256:
                return saved.get("build")
        except ValueError:
            pass  # A corrupt marker is repaired only after all inputs have passed verification.
    return None


def game_paths(root):
    runtime = local(root / "game") if WINDOWS else root
    data = data_root(root)
    return runtime, runtime if data == root else data


def prepare_runtime(root, assets, marker, say, log):
    from build_game import build_guest
    from overlays import prepare_overlays, prepare_world
    previous = saved_build(marker)
    runtime, game = game_paths(root)
    # An interrupted rebuild must not leave a stale Easy Setup completion flag.
    marker.unlink(missing_ok=True)
    say("progress 0.955 Preparing menus and traffic")
    prepare_overlays(assets, game)
    prepare_world(assets, game, say)
    build = build_guest(assets, game, say, previous, log, runtime=runtime)
    return build, build is previous


def installation_target(assets, selected=None, *, separate=False):
    target = local(assets / ".installed")
    if separate or target.exists():
        return target
    if (assets / "default.xex").is_file():
        return assets
    # Reuse a complete sibling install without touching it. New sources stay local.
    adjacent = local(asset_directory(assets))
    if adjacent != assets and ((selected and selected.resolve() == adjacent) or
            (not selected and all(p.name in ("SETUP.txt", READY, LEGACY_READY) for p in assets.iterdir()))):
        return adjacent
    return target


def install(root, args, say, log=None):
    data = data_root(root)
    assets = local(data / "assets")
    assets.mkdir(parents=True, exist_ok=True)
    if WINDOWS and (root / "game/assets").exists():
        raise ValueError("Move the extra game/assets directory aside.")
    target = installation_target(assets, args.game, separate=data != root)
    if target.exists() and not (target / "default.xex").is_file():
        raise ValueError("Incomplete assets/.installed directory. Move it aside and prepare again.")
    if target not in (assets, assets / ".installed"):
        verify_assets(target, PACKS[:2])
    existing = target.is_dir()
    source = args.game or (target if existing else find_disc(assets))
    locations = [target, assets]
    if source.is_dir():
        locations.append(source)
    say("progress 0.010 Checking Title Update 6")
    files = [(package_file("update", args.tu, PACKS[1], locations), PACKS[1])]
    # Honor older callers' explicit selections. Never import loose add-ons by default.
    for key, pack in zip(DLC_KEYS, PACKS[2:]):
        selected = getattr(args, key, None)
        if selected:
            files.append((package_file(key, selected, pack, locations), pack))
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
        for (path, index), pack in files:
            dest = local(target / pack[1])
            if existing and dest.exists():
                verify_file(dest, pack)
                continue
            if target not in (assets, assets / ".installed"):
                raise ValueError("Install add-ons from the launcher that owns the shared game files.")
            copy = stage / pack[1]
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy_package(path, index, pack, copy)
            verify_file(copy, pack)
            if existing:
                dest.parent.mkdir(parents=True, exist_ok=True)
                xdvdfs.publish_noreplace(copy, dest)
        verify_assets(target if existing else stage, PACKS[:2])
        if not existing:
            xdvdfs.publish_noreplace(stage, target)
        build, reused = prepare_runtime(root, target, marker, say, log)
        # Publish readiness only after all local transformations and linking succeed.
        with tempfile.NamedTemporaryFile(dir=assets, mode="w", delete=False) as temp:
            json.dump({"disc": MANIFEST_SHA256, "format": 3, "directory": target.name, "build": build}, temp)
        try:
            os.replace(temp.name, marker)
            pending = local(data / PENDING)
            if pending.is_file() and pending.read_bytes() == b"Prepare game files after updating.\n":
                pending.unlink()
        finally:
            Path(temp.name).unlink(missing_ok=True)
    say("progress 1.000 Already built" if reused else "progress 1.000 Game files ready")


def windows_intro_preference(root):
    prefs = local(root / "launcher/preferences.ini")
    if prefs.is_file():
        with prefs.open(encoding="utf-8-sig", errors="replace") as stream:
            for line in stream:
                if line.rstrip("\r\n") in ("skip_intro=0", "skip_intro=1"):
                    return line.startswith("skip_intro=1")
    return None


def launch(root, dry_run, fds, *, instance=7, renderer=None, diagnostic=False, deck=False, skip_intro=None):
    data = data_root(root)
    if local(data / PENDING).exists():
        raise ValueError("Select Prepare files to finish updating the game.")
    if WINDOWS:
        marker = local(data / "assets" / READY)
        if not marker.is_file() or not marker.stat().st_size or (managed() and not prepared_build(root)):
            raise ValueError("Select Prepare files to build the game for this version.")
        runtime, directory = game_paths(root)
        for name in ("Crackdown.exe", "Crackdown.update.dll", "dxcompiler.dll", "dxil.dll",
                     "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll"):
            file = local((directory if name == "Crackdown.update.dll" else runtime) / name)
            if not file.is_file() or not file.stat().st_size:
                raise ValueError(f"Restore the runtime file {file}")
        if (runtime / "assets").exists():
            raise ValueError("Move the extra game/assets directory aside.")
        profile = "hdd" if instance == 1 else f"hdd{instance}"
        for name in (profile, profile + "/profile.bin", "settings.toml"):
            file = local(directory / name)
            if file.is_file() and file.stat().st_nlink > 1:
                raise ValueError(f"Refusing redirected data at {file}")
        assets = local(data / "assets")
        verify_assets(local(assets / ".installed" if data != root else asset_directory(assets)), PACKS[:2])
        command = [str(runtime / "Crackdown.exe"), "--instance", str(instance)]
        if deck:
            command.append("--deck")
        if renderer:
            command += ["--renderer", renderer]
        env = launch_environment()
        if skip_intro is None:
            skip_intro = windows_intro_preference(data)
        if skip_intro is not None:
            env["XEX_SKIP_INTRO"] = "1" if skip_intro else "0"
        if diagnostic:
            env.update(XEX_DIAGNOSTICS="1", XEX_HITCH_TRACE="1")
    else:
        sys.path.insert(0, str(ROOT / "linux"))
        import launcher
        directory, command, env = launcher.prepare(root, argparse.Namespace(instance=7, diagnostic=False))
        launcher.ensure_menus(root, directory, repair=not dry_run)
    if dry_run:
        print(json.dumps(command))
        return 0
    return subprocess.call(command, cwd=directory, env=env, pass_fds=fds)


def prepared_build(root):
    """Check the platform's local module identity and generated overlays without preparing them."""
    data = data_root(root)
    if local(data / PENDING).exists():
        return False
    from build_game import guest_identity
    from overlays import overlays_ready
    runtime, game = game_paths(root)
    previous = saved_build(local(data / "assets" / READY))
    return isinstance(previous, dict) and guest_identity(game, previous, runtime=runtime) is previous and overlays_ready(game)


def scan_package(pack, target, assets, sources):
    canonical = target / pack[1]
    adjacent = target not in (assets, assets / ".installed")
    if target.exists() and (adjacent or canonical.exists()):
        # Setup cannot replace a damaged installed file or repair an adjacent tree.
        if not canonical.exists():
            return "missing"
        verify_file(local(canonical), pack)
        return "installed"
    state = "missing"
    for match in checked_packages(package_candidates(pack, [target, assets, *sources]), pack):
        if not match:
            if state == "missing":
                state = "invalid"
        else:
            if state == "ready":
                return "multiple"
            state = "ready"
    return state


def dlc_paths(root):
    data = data_root(root)
    assets = local(data / "assets")
    target = local(assets / ".installed" if data != root else asset_directory(assets))
    # A raw pack in the input tree has not been installed until a disc exists there.
    if target == assets and not (target / "default.xex").is_file():
        target = local(assets / ".installed")
    return assets, target


def check_dlc(root, target, key, pack):
    verify_file(local(target / pack[1]), pack)
    if key == "dlc1":
        from overlays import dlc_menu_ready
        if not dlc_menu_ready(game_paths(root)[1]):
            raise ValueError("Repair the Free-For-All menu in DLC.")


def scan_dlc(root, report=None):
    """Check each add-on independently. Never mix these results into base readiness."""
    states = {}
    for key, pack in zip(DLC_KEYS, PACKS[2:]):
        state = "invalid"
        try:
            assets, target = dlc_paths(root)
            if (target / pack[1]).exists():
                state = "damaged"
                check_dlc(root, target, key, pack)
                state = "installed"
            else:
                state = scan_package(pack, target, assets, [])
        except (OSError, ValueError):
            pass
        states[key] = state
        if report is not None:
            report(key, state)
    return states


def verify_dlc(root, key, say):
    pack = PACKS[DLC_KEYS.index(key) + 2]
    say(f"progress 0.050 Verifying {pack[0]}")
    try:
        check_dlc(root, dlc_paths(root)[1], key, pack)
    except (OSError, ValueError) as error:
        raise WrongInput(key, f"Repair {pack[0]} in DLC. {error}") from error
    say(f"progress 1.000 {pack[0]} verified")


def install_dlc(root, key, selected, say):
    """Install or repair one add-on under the setup lock. Keep the build receipt intact."""
    if not prepared_build(root):
        raise ValueError("Prepare the game files before installing DLC.")
    assets, target = dlc_paths(root)
    if target not in (assets, assets / ".installed"):
        raise ValueError("Install add-ons from the launcher that owns the shared game files.")
    pack = PACKS[DLC_KEYS.index(key) + 2]
    say(f"progress 0.050 Checking game files and {pack[0]}")
    verify_assets(target, PACKS[:2])
    dest = local(target / pack[1])
    existing = dest.exists()
    valid = False
    if existing:
        try:
            verify_file(dest, pack)
            valid = True
        except ValueError:
            if target == assets or not dest.is_file() or dest.stat().st_nlink != 1:
                raise WrongInput(key, f"Move the damaged {pack[0]} file aside first: {dest}") from None
    if selected or not valid:
        path, index = package_file(key, selected, pack, (target, assets))
    say(f"progress 0.450 Preparing {pack[0]}")
    with tempfile.TemporaryDirectory(prefix=".dlc-", dir=assets) as tmp:
        source = dest
        if not valid:
            source = Path(tmp) / dest.name
            copy_package(path, index, pack, source)
            verify_file(source, pack)
        if key == "dlc1":
            from overlays import prepare_dlc_menu
            prepare_dlc_menu(target, game_paths(root)[1], source)
        if not valid:
            dest.parent.mkdir(parents=True, exist_ok=True)
            if existing:
                backup = Path(tempfile.mkdtemp(prefix=".dlc-backup-", dir=assets)) / dest.name
                say(f"progress 0.900 Backing up the damaged file to {backup}")
                xdvdfs.publish_noreplace(dest, backup)
            try:
                xdvdfs.publish_noreplace(source, dest)
            except OSError:
                if existing and not dest.exists():
                    xdvdfs.publish_noreplace(backup, dest)
                raise
    say(f"progress 1.000 {pack[0]} installed")


def scan_assets(root, report=None):
    """Inspect standalone setup inputs without creating a directory, lock, marker or log."""
    states = dict.fromkeys(("game", "update", "build"), "missing")
    def result(key, state):
        states[key] = state
        if report is not None:
            report(key, state)

    try:
        data = data_root(root)
        assets = local(data / "assets")
        target = installation_target(assets, separate=data != root)
    except (OSError, ValueError):
        for key in states:
            result(key, "missing" if key == "build" else "invalid")
        return states
    existing = target.exists()
    try:
        discs = [target] if existing else (disc_candidates(assets) if assets.exists() else [])
        game = "missing"
    except (OSError, ValueError):
        discs, game = [], "invalid"
    sources = discs if len(discs) == 1 and discs[0].is_dir() else []
    try:
        state = scan_package(PACKS[1], target, assets, sources)
    except (OSError, ValueError):
        state = "invalid"
    result("update", state)

    if ((existing and not (target / "default.xex").is_file()) or
            (WINDOWS and (root / "game/assets").exists())):
        game = "invalid"
    elif len(discs) > 1:
        game = "multiple"
    elif len(discs) == 1:
        try:
            import_disc(local(discs[0]), MANIFEST)
            game = "installed" if existing else "ready"
        except (OSError, ValueError):
            game = "invalid"
    result("game", game)
    try:
        built = prepared_build(root)
    except (OSError, ValueError):
        built = False
    result("build", "ready" if built else "missing")
    return states


def deck_play(root, args, fds):
    if not prepared_build(root):
        if args.dry_run:
            raise ValueError("Game files need preparation. Start the Steam shortcut without --dry-run.")
        inputs = argparse.Namespace(game=None, tu=None, dlc1=None, dlc2=None)
        install(root, inputs, lambda line: print(line, flush=True))
    return launch(root, args.dry_run, fds, instance=args.instance, renderer=args.renderer,
                  diagnostic=args.diagnostic, deck=True, skip_intro=args.skip_intro)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--recomplauncher", action="store_true")
    actions = parser.add_subparsers(dest="action", required=True)
    actions.add_parser("scan", help="Verify available setup files without installing them")
    actions.add_parser("scan-dlc", help="Check available and installed add-ons")
    actions.add_parser("verify-dlc").add_argument("key", choices=DLC_KEYS)
    addon = actions.add_parser("install-dlc", help="Install or repair one optional add-on")
    addon.add_argument("key", choices=DLC_KEYS)
    addon.add_argument("--file", type=Path)
    actions.add_parser("ready", help="Check the build receipt without modifying files")
    prepare = actions.add_parser("prepare")
    prepare.add_argument("--diagnostic", action="store_true")
    prepare.add_argument("--game", "--iso", "--game-folder", type=Path)
    prepare.add_argument("--tu", type=Path)
    for key in DLC_KEYS:
        prepare.add_argument("--" + key, type=lambda value: Path(value) if value else None)
    actions.add_parser("launch").add_argument("--dry-run", action="store_true")
    deck = actions.add_parser("deck", help="Prepare and play the Windows package on Steam Deck through Proton")
    deck.add_argument("--renderer", choices=("d3d11", "d3d12", "vulkan"), help="Override the graphics API for this run")
    deck.add_argument("--instance", type=int, choices=range(1, 9), default=7)
    deck.add_argument("--skip-intro", action=argparse.BooleanOptionalAction, help="Skip startup videos and Press Start")
    deck.add_argument("--dry-run", action="store_true", help="Check a prepared installation and print the game command")
    deck.add_argument("--diagnostic", action="store_true", help="Record game diagnostics for this run")
    args = parser.parse_args()
    if args.action == "deck" and not WINDOWS:
        parser.error("Use the Windows package's bundled python.exe through Proton for deck mode.")
    if args.recomplauncher:
        os.environ["RECOMPLAUNCHER"] = "1"
    root = args.root.resolve(strict=True)
    if args.action == "ready":
        return 0 if prepared_build(root) else 1
    if args.action in ("scan", "scan-dlc"):
        scan = scan_assets if args.action == "scan" else scan_dlc
        scan(root, lambda key, state: print(f"asset {key} {state}", flush=True))
        return 0
    with exclusive(root) as fds:
        if args.action == "deck":
            return deck_play(root, args, fds)
        if args.action == "launch":
            return launch(root, args.dry_run, fds)
        output = nullcontext()
        if args.action == "prepare" and args.diagnostic:
            logs = local(data_root(root) / "launcher/logs")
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
                if args.action == "install-dlc":
                    install_dlc(root, args.key, args.file, say)
                elif args.action == "verify-dlc":
                    verify_dlc(root, args.key, say)
                else:
                    install(root, args, say, log)
            except (OSError, ValueError) as error:
                say(" ".join(str(error).splitlines()))
                return 1
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
