"""Build the native Linux release using a reviewed list of files."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "linux"))
from launcher import LIBRARIES  # noqa: E402
from package_overlays import overlay_files, recipe_bytes

OVERLAYS = ROOT / "out/build/release"
LINUX = ROOT / "out/build/linux-native"
CHECKSUMS = "support/SHA256SUMS"

# Ubuntu 22.04 FAudio and stb, plus SDL 2.30.3 with runtime-loaded device
# backends. The distro SDL2 build would require X11, Wayland and Pulse at load.
AUDIO_FILES = {
    "lib/libFAudio.so.0": "fcc908fbbc4635bb588d37dd5cdb478a0284c46983a8deecbcdaa599f89715c8",
    "lib/libstb.so.0": "0dd93920a5f563fa31cf45cfdbb91b7efe86b5622d3ee01a445972510c9ab5e1",
    "lib/libSDL2-2.0.so.0": "07435e103e7927ed4e520d30492855933a93febc4b0965a37967f09dffb9b17a",
    "licenses/native/libfaudio0.copyright": "a468d2cd97b76dcf62a99139387805a1684fff8e473ae8a7e956713e67c01139",
    "licenses/native/libstb0.copyright": "828b91ab7cacb1a7d77e615d44e53bb76150a969ad5ddbf4c74e2ef5690d0eb7",
    "licenses/SDL2/LICENSE.txt": "9b9e1764f06701bcf7ce21e942c682d5921ba0900c6fca760321b1c8837a9662",
}


def compiler_inputs(compiler=OVERLAYS / "compiler", generated=ROOT / "generated"):
    for name in ("game.toml", "game.overrides", "xdk4802.toml", "frame_rate.toml", "free_aim.toml",
                 "free_aim_hud.toml", "free_aim_pose.toml", "intro_skip.toml", "distant_objects.toml",
                 "distant_traffic.toml", "traffic_activity.toml", "population_traffic.toml", "distant_people.toml",
                 "population_people.toml", "character_lod.toml", "distant_buildings.toml", "building_slots.toml"):
        file = compiler / "config" / name
        source = generated / "game/overrides.txt" if name == "game.overrides" else ROOT / "config" / name
        if source.read_bytes() != file.read_bytes():
            raise ValueError(f"Stale compiler configuration {name}")
        yield "compiler/config/" + name, file
    for name in ("ppc_context.h", "ppc_ops.h", "ppc_vmx.h"):
        yield "compiler/include/cpu/" + name, ROOT / "sdk/runtime/cpu" / name


def payload(windows=False):
    base = "support/payload/" if windows else "payload/"
    yield "recomplauncher.json", ROOT / "recomplauncher.json"
    yield ("support/Read me.md" if windows else "RECOMPLAUNCHER.md"), ROOT / "docs/RECOMPLAUNCHER.md"
    yield "assets/SETUP.txt", ROOT / "launcher/SETUP.txt"
    for name in ("game_files.py", "setup_backend.py", "rar_reader.py", "disc_import.py", "title_art.py",
                 "check_updates.py", "incremental.py", "build_game.py"):
        yield base + name, ROOT / "launcher" / name
    yield "mods/Read me.txt", ROOT / "launcher/MODS.txt"
    yield base + "mods.py", ROOT / "launcher/mods.py"
    yield base + "dredd.py", ROOT / "launcher/dredd.py"
    if windows:
        yield base + "archive.dll", ROOT / "out/build/rar-windows/bin/Release/archive.dll"
    else:
        yield base + "libarchive.so", ROOT / "out/build/rar-linux/libarchive/libarchive.so.13.8.11"
    release = ROOT / "launcher/release.json"
    if release.is_file():
        from check_updates import release_info
        release_info(release)
        yield base + "release.json", release
    for rel, file in overlay_files():
        yield base + rel, file
    yield base + "extract_xdvdfs.py", ROOT / "tools/extract_xdvdfs.py"
    yield base + "disc-manifest.json", ROOT / "out/launcher/disc-manifest.json"


def package_stream(name, file):
    """Keep the mirrored profile separate from the standalone release identity."""
    release = ROOT / "launcher/release.json"
    trimmed = recipe_bytes(file)
    if trimmed is not None:
        return io.BytesIO(trimmed)
    if name != "recomplauncher.json":
        return file.open("rb")
    raw = file.read_bytes()
    manifest = json.loads(raw)
    if not isinstance(manifest, dict) or "repo" in manifest:
        raise ValueError("Mirrored RecompLauncher profile must omit repo.")
    if not release.is_file():
        return io.BytesIO(raw)
    from check_updates import release_info
    _, version, _ = release_info(release)
    programs = [f"Crackdown-The-Agency-Edition-{version}-Linux-x86_64.AppImage",
                "Play Crackdown.exe", "linux/recomplauncher.sh"]
    if any(manifest[key]["program"] != programs for key in ("prepare", "start")):
        raise ValueError("Update the RecompLauncher program names for this release.")
    return io.BytesIO(raw)


def shared_notices():
    yield "libarchive/LICENSE.txt", ROOT / "tools/licenses/libarchive-3.8.11/LICENSE.txt"
    yield "INTEGRATION_CREDITS.md", ROOT / "docs/CREDITS.md"
    yield "BLOODIER_EDITION_LICENSE.txt", ROOT / "docs/BLOODIER_EDITION_LICENSE.txt"
    yield "Xenia.txt", ROOT / "tools/licenses/Xenia.txt"
    for name in ("imgui-src/LICENSE.txt", "sdl3-src/LICENSE.txt", "tomlplusplus-src/LICENSE",
                 "vulkan_headers-src/LICENSE.md", "vulkan_headers-src/LICENSES/Apache-2.0.txt",
                 "vulkan_headers-src/LICENSES/MIT.txt"):
        yield name, OVERLAYS / "_deps" / name
    for name in ("assets/fonts/OFL.txt", "assets/gamerpics/README.md", "assets/keys/LICENSE.txt",
                 "third_party/stb/LICENSE.txt", "third_party/nlohmann/LICENSE.MIT"):
        yield "RexLiveless/" + name, ROOT / "third_party/rexliveless" / name


def inputs():
    yield from payload()
    yield "linux/recomplauncher.sh", ROOT / "linux/recomplauncher.sh"
    yield "Crackdown.sh", ROOT / "linux/Crackdown.sh"
    yield "LINUX-LAUNCHER.md", ROOT / "linux/README.md"
    for name in ("launcher.py", "frontend.py", "skyline.svg"):
        yield "linux/" + name, ROOT / "linux" / name
    yield "linux/agency.png", ROOT / "out/launcher/Agency-release.png"
    # A fresh portable build pairs the current config with its generated overrides.
    portable = ROOT / "out/build/portable"
    if (portable / "compiler/config/game.toml").is_file():
        yield from compiler_inputs(portable / "compiler", portable / "generated")
    else:
        yield from compiler_inputs()
    yield "compiler/xex_recomp", LINUX / "compiler/xex_recomp"
    yield "compiler/include/exports.h", ROOT / "linux/guest/exports.h"
    from package_linux_compiler import linux_toolchain
    yield from linux_toolchain()
    for name in ("LICENSE", "THIRD_PARTY.txt"):
        yield "licenses/XEXRecomp/" + name, ROOT / "sdk" / name
    for name in ("Crackdown", *LIBRARIES):
        yield name, LINUX / name
    for pkg in ("libfaudio0", "libstb0"):
        yield f"licenses/native/{pkg}.copyright", Path("/usr/share/doc") / pkg / "copyright"
    yield "licenses/SDL2/LICENSE.txt", Path("/usr/local/share/licenses/SDL2/LICENSE.txt")
    for name in ("LICENSE-LLVM.txt", "LICENSE-MS.txt"):
        yield "licenses/DXC/" + name, ROOT / ".deps/native-linux/dxc-1.8.2505.1" / name
    for name, file in shared_notices():
        yield "licenses/" + name, file
    for name in ("COPYING.LGPLv2.1", "LICENSE.md"):
        license_file = ROOT / ".deps/native-linux/ffmpeg" / name
        if license_file.is_file():
            yield "licenses/FFmpeg/" + name, license_file
    yield "licenses/LLVM-LICENSE.txt", OVERLAYS / "compiler/LLVM-LICENSE.txt"


def package(output):
    prefix = output.name.removesuffix(".tar.gz") + "/"
    files = list(inputs())
    seen = {"sha256sums", CHECKSUMS.casefold()}
    for name, file in files:
        if (name.casefold() in seen or ":" in name or "\\" in name or
                any(part in ("", ".", "..") for part in name.split("/"))):
            raise ValueError(f"Duplicate or unsafe archive path {name}")
        seen.add(name.casefold())
        if not file.is_file() or file.is_symlink() or not file.stat().st_size:
            raise ValueError(f"Missing or unsafe input {file}")
        with file.open("rb") as stream:
            header = stream.read(4)
            if name in ("Crackdown", "compiler/xex_recomp", "compiler/clang++", "compiler/ld.lld") or name.startswith("lib/"):
                if header != b"\x7fELF":
                    raise ValueError(f"Expected ELF file {file}")
    output.parent.mkdir(parents=True, exist_ok=True)
    if not AUDIO_FILES.keys() <= {name for name, _ in files}:
        raise ValueError("Missing Linux audio runtime or license")
    lines = []
    with output.open("xb") as target:
        try:
            with tarfile.open(mode="w:gz", fileobj=target, compresslevel=1) as archive:
                for name, file in files:
                    with package_stream(name, file) as source:
                        data = source.read()
                    digest = hashlib.sha256(data).hexdigest()
                    if name in AUDIO_FILES and digest != AUDIO_FILES[name]:
                        raise ValueError(f"Review changed Linux audio dependency {name}")
                    entry = tarfile.TarInfo(prefix + name)
                    entry.size = len(data)
                    entry.mode = 0o755 if name in ("Crackdown", "Crackdown.sh", "linux/recomplauncher.sh", "compiler/xex_recomp", "compiler/clang++", "compiler/ld.lld") else 0o644
                    entry.mtime = 1609459200
                    archive.addfile(entry, io.BytesIO(data))
                    lines.append(f"{digest}  {name}\n")
                manifest = "".join(lines).encode()
                entry = tarfile.TarInfo(prefix + CHECKSUMS)
                entry.size = len(manifest)
                entry.mtime = 1609459200
                archive.addfile(entry, io.BytesIO(manifest))
        except BaseException:
            output.unlink()
            raise
    print(f"Linux package {output} with {len(files)} inputs, {output.stat().st_size:,} bytes")
    print("Extract on Linux and run ./Crackdown.sh or use RecompLauncher.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "out/release/Crackdown-Linux.tar.gz")
    args = parser.parse_args()
    try:
        package(args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
