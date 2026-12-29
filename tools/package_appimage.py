"""Wrap a locally audited Crackdown Linux tarball in an offline Type 2 AppImage."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_release import DISC, LINUX_APPS, LOGO, ROOT, allowed, members, require
from build_game import digest
from game_files import PACKS

# AppImage/type2-runtime, build fedfad51acc2860b2916a1eef32ba4a500ff31ef.
RUNTIME_SHA = "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46"
LICENSE_SHA = "aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1"
SUMS = "support/SHA256SUMS"
EXECUTABLES = LINUX_APPS | {"AppRun"}
DESKTOP = b"""[Desktop Entry]
Type=Application
Name=Crackdown: The Agency Edition
Exec=AppRun
Icon=crackdown
Categories=Game;ActionGame;
Terminal=false
"""
APPRUN = b"""#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then
    CRACKDOWN_DATA=$RECOMPLAUNCHER_DATA
elif [ -z "${CRACKDOWN_DATA:-}" ]; then
    case "${XDG_DATA_HOME:-}" in
        /*) CRACKDOWN_DATA=$XDG_DATA_HOME/Crackdown ;;
        *) CRACKDOWN_DATA=$HOME/.local/share/Crackdown ;;
    esac
fi
case "$CRACKDOWN_DATA" in
    /*) ;;
    *) echo "Choose an absolute Crackdown data folder." >&2; exit 2 ;;
esac
export APPDIR="$here" CRACKDOWN_APPIMAGE=1 CRACKDOWN_DATA
case "${1:-}" in
    prepare|launch) exec "$here/linux/recomplauncher.sh" "$@" ;;
    *) exec "$here/Crackdown.sh" "$@" ;;
esac
"""


def mode(name):
    return 0o755 if name in EXECUTABLES else 0o644


def unpack(archive, folder, prefix):
    """Use the release audit's path and mode rules without requiring original disc files."""
    hashes, seen = {}, set()
    total = 0
    for full, size, stream, executable in members(archive, False):
        name = full.removeprefix(prefix)
        require(full.startswith(prefix) and name.casefold() not in seen and allowed(name, False)
                and all(part and not part.endswith((" ", ".")) and not re.search(r'[\\:*?"<>|\x00-\x1f]', part)
                        for part in name.split("/")), f"Unsafe or duplicate Linux member {full}")
        seen.add(name.casefold())
        require(executable == (name in LINUX_APPS), f"Incorrect executable bit on {full}")
        total += size
        require(0 < size <= 512 << 20 and total <= 2 << 30, f"Unexpected size for {full}")
        target = folder / name
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("xb") as out:
            header = stream.read(4)
            require(header not in (b"XEX2", b"XUIZ", b"DDS ", b"PIRS", b"LIVE"), f"Game content in {full}")
            if name in {"Crackdown", "payload/libarchive.so"} or name.startswith("lib/") or (
                    executable and name.startswith("compiler/")):
                require(header == b"\x7fELF", f"Expected ELF binary at {full}")
            out.write(header)
            shutil.copyfileobj(stream, out, 1 << 20)
        require(target.stat().st_size == size, f"Truncated Linux member {full}")
        target.chmod(mode(name))
        hashes[name] = digest(target)
    expected = {}
    for line in (folder / SUMS).read_text(encoding="utf-8").splitlines():
        value, _, name = line.partition("  ")
        require(name and name not in expected and re.fullmatch("[a-f0-9]{64}", value), f"Invalid inventory row {line}")
        expected[name] = value
    require(SUMS not in expected and hashes == {**expected, SUMS: hashes[SUMS]}, "Linux inventory mismatch")
    required = LINUX_APPS | {"payload/setup_backend.py", "payload/build_game.py", "payload/overlays.py",
        "payload/game_files.py", "payload/disc_import.py", "payload/title_art.py", "payload/mods.py", "payload/dredd.py",
        "payload/rar_reader.py", "payload/libarchive.so", "licenses/libarchive/LICENSE.txt",
        "linux/launcher.py", "linux/frontend.py", "linux/skyline.svg", "assets/SETUP.txt", "mods/Read me.txt",
        "lib/libFAudio.so.0", "lib/libstb.so.0", "lib/libSDL2-2.0.so.0", "licenses/SDL2/LICENSE.txt",
        "licenses/native/libfaudio0.copyright", "licenses/native/libstb0.copyright"}
    require(required <= hashes.keys(), f"Missing Linux files {required - hashes.keys()}")
    require(hashes.get("linux/agency.png") == LOGO and hashes.get("payload/disc-manifest.json") == DISC,
            "Unexpected launcher icon or disc inventory")
    disc = json.loads((folder / "payload/disc-manifest.json").read_bytes())
    banned = {value for _, value in disc.values()} | {pack[3] for pack in PACKS}
    require(not banned.intersection(hashes.values()), "Game content in Linux package")
    return hashes


def check_profile(folder, release, image):
    require(json.loads((folder / "payload/release.json").read_bytes()) == release, "Wrong Linux release metadata")
    manifest = json.loads((folder / "recomplauncher.json").read_bytes())
    source = json.loads((ROOT / "recomplauncher.json").read_bytes())
    source.setdefault("repo", release["repo"])
    require(manifest == source and manifest["repo"] == release["repo"], "Stale RecompLauncher profile")
    for action in ("prepare", "start"):
        programs = manifest[action]["program"]
        require(programs[0] == image and "linux/recomplauncher.sh" in programs,
                f"Missing AppImage or extracted {action} program")


def metadata(folder, hashes, deps):
    runtime = (deps / "runtime-x86_64").read_bytes()
    license_text = (deps / "appimage-license.txt").read_bytes()
    require(sha256(runtime).hexdigest() == RUNTIME_SHA and sha256(license_text).hexdigest() == LICENSE_SHA,
            "Unexpected AppImage runtime or license")
    icon = (folder / "linux/agency.png").read_bytes()
    for name, content in {"AppRun": APPRUN, "crackdown.desktop": DESKTOP, "crackdown.png": icon,
                          ".DirIcon": icon, "licenses/AppImage.txt": license_text}.items():
        with (folder / name).open("xb") as file:
            file.write(content)
        (folder / name).chmod(mode(name))
        hashes[name] = sha256(content).hexdigest()
    return runtime


def build(folder, image, runtime):
    squash = image.parent / "payload.squashfs"
    subprocess.run(["mksquashfs", folder, squash, "-noappend", "-all-root", "-no-xattrs", "-no-progress",
                    "-all-time", "1609459200", "-mkfs-time", "1609459200", "-processors", "2",
                    "-comp", "zstd", "-Xcompression-level", "8"], check=True)
    with image.open("xb") as out, squash.open("rb") as payload:
        out.write(runtime)
        shutil.copyfileobj(payload, out, 1 << 20)
    image.chmod(0o755)


def check_image(image, runtime, hashes):
    with image.open("rb") as stream:
        require(stream.read(len(runtime)) == runtime and stream.read(4) == b"hsqs", "Incorrect AppImage header")
    work = image.parent
    offset = subprocess.check_output([image, "--appimage-offset"], cwd=work, timeout=15)
    require(int(offset) == len(runtime), "Incorrect SquashFS offset")
    subprocess.run([image, "--appimage-extract"], cwd=work, stdout=subprocess.DEVNULL, check=True, timeout=180)
    app = work / "squashfs-root"
    actual = {}
    for path in app.rglob("*"):
        require(not path.is_symlink() and (path.is_file() or path.is_dir()), f"Unexpected image entry {path}")
        if path.is_file():
            name = path.relative_to(app).as_posix()
            require(path.stat().st_mode & 0o7777 == mode(name), f"Wrong AppImage permissions for {name}")
            actual[name] = digest(path)
    require(actual == hashes, "Extracted image differs from the verified package")
    print(f"Verified Type 2 runtime, launcher profile, {len(actual)} file hashes and permissions")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", required=True, type=Path, help="Private Linux .tar.gz")
    parser.add_argument("--output", required=True, type=Path, help="Full path to the release .AppImage")
    parser.add_argument("--runtime-dir", type=Path, default=ROOT / "out/appimage-deps")
    parser.add_argument("--verify", action="store_true", help="Recheck an existing AppImage against the tarball")
    args = parser.parse_args()
    release = json.loads((ROOT / "launcher/release.json").read_bytes())
    stem = "Crackdown-The-Agency-Edition-" + release["version"] + "-Linux"
    output = args.output.absolute()
    require(output.name == stem + "-x86_64.AppImage", "Incorrect AppImage filename")
    require(args.verify or not os.path.lexists(output), "Use a fresh AppImage destination")
    # Always use Linux storage, even when the release worktree or TMPDIR is on NTFS.
    with tempfile.TemporaryDirectory(prefix="crackdown-appimage-", dir="/tmp") as tmp:
        folder = Path(tmp) / "Crackdown AppDir"
        folder.mkdir()
        hashes = unpack(args.archive, folder, stem + "-experimental/")
        check_profile(folder, release, output.name)
        runtime = metadata(folder, hashes, args.runtime_dir)
        image = Path(tmp) / output.name
        if args.verify:
            shutil.copyfile(output, image)
            image.chmod(0o755)
        else:
            build(folder, image, runtime)
        check_image(image, runtime, hashes)
        value = digest(image)
        if not args.verify:
            output.parent.mkdir(parents=True, exist_ok=True)
            with output.open("xb") as target, image.open("rb") as stream:
                shutil.copyfileobj(stream, target, 1 << 20)
            output.chmod(0o755)
        require(digest(output) == value, "AppImage output copy failed verification")
        print(output, image.stat().st_size, "bytes, SHA-256", value)


if __name__ == "__main__":
    main()
