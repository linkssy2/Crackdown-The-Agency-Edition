"""Audit a candidate archive independently, without extracting or executing anything."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import stat
import sys
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
from game_files import PACKS

LOGO = "047fdb84ec013e619ee22c0ee0d240ba8682bc9279d83180a05ee4de3f3df313"
DISC = "d6f68e070acfc51801daf861148ac252381e8f4682943dafa885817820349111"
WIN_APPS = {"Crackdown Launcher.exe", "Play Crackdown.exe", "game/Crackdown.exe"}
LINUX_APPS = {"Crackdown", "Crackdown.sh", "linux/recomplauncher.sh",
              "compiler/clang++", "compiler/ld.lld", "compiler/xex_recomp"}
PNG = b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR"
END = b"\0\0\0\0IEND\xaeB\x60\x82"


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def trusted_inputs():
    manifest = (ROOT / "out/launcher/disc-manifest.json").read_bytes()
    require(sha256(manifest).hexdigest() == DISC, "Untrusted source disc manifest")
    disc = json.loads(manifest)
    banned = {digest for size, digest in disc.values()} | {pack[3] for pack in PACKS}
    art = {LOGO: "agency"}
    for folder in ("resources/hd-ui", "third_party/rexliveless/assets"):
        for path in (ROOT / folder).rglob("*.png"):
            art[sha256(path.read_bytes()).hexdigest()] = folder
    return banned, art


def check_images(name, data, art):
    found = Counter()
    for match in re.finditer(PNG, data):
        pos = match.start()
        if data[pos+16:pos+24] == bytes(8):  # Empty PNG header template in the encoder.
            continue
        end = data.find(END, pos)
        digest = sha256(data[pos:end+len(END)]).hexdigest()
        require(end > 0 and digest in art, f"Unknown PNG in {name} at byte {pos}")
        found[art[digest]] += 1
    if name in WIN_APPS:
        require(found["agency"] == 1, f"Missing or duplicate approved logo in {name}")
    if name in WIN_APPS - {"game/Crackdown.exe"}:
        require(sum(found.values()) == 1, f"Unexpected launcher art in {name}")
    return found


def members(path, windows):
    if windows:
        with zipfile.ZipFile(path) as archive:
            for item in archive.infolist():
                require(item.orig_filename == item.filename and not item.is_dir() and
                        stat.S_IFMT(item.external_attr >> 16) in (0, stat.S_IFREG) and
                        not item.external_attr & 0x400, f"Unsafe ZIP member {item.filename}")
                with archive.open(item) as stream:
                    yield item.filename, item.file_size, stream, False
    else:
        with tarfile.open(path, "r|gz") as archive:
            for item in archive:
                require(item.isfile() and not item.linkname and not item.sparse and
                        item.mode in (0o644, 0o755), f"Unsafe tar member {item.name}")
                with archive.extractfile(item) as stream:
                    yield item.name, item.size, stream, item.mode == 0o755


def allowed(name, windows):
    if name in {"assets/SETUP.txt", "support/SHA256SUMS", "recomplauncher.json", "mods/Read me.txt"}:
        return True
    if name == ("support/payload/archive.dll" if windows else "payload/libarchive.so"):
        return True
    if windows:
        if name in WIN_APPS or name in {"support/Read me.md"}:
            return True
        if re.fullmatch(r"game/(avcodec-62|avutil-60|swresample-6|dxcompiler|dxil|msvcp140(_atomic_wait)?|vcruntime140(_1)?)\.dll", name):
            return True
        if name.startswith("support/payload/python/"):
            return bool(re.fullmatch(r"support/payload/python/(LICENSE\.txt|python\.exe|python312\._pth|"
                                     r"(DLLs/)?[\w.-]+\.(dll|pyd)|Lib/[\w/]+\.py)", name))
        if not name.startswith(("support/", "game/compiler/")):
            return False
        name = name.split("/", 1)[1]
    elif name in LINUX_APPS or name in {"linux/agency.png", "linux/skyline.svg", "linux/frontend.py",
                                        "linux/launcher.py", "LINUX-LAUNCHER.md", "RECOMPLAUNCHER.md"}:
        return True
    elif name == "lib/libSDL2-2.0.so.0" or re.fullmatch(r"lib/lib[\w+-]+\.so(\.\d+)*", name):
        return True
    return bool(re.fullmatch(
        r"licenses/(.+/)?(LICENSE(-LLVM|-MS|-MIT)?(\.txt|\.md|\.MIT)?|[\w-]+\.copyright|"
        r"(Apache-2\.0|MIT|LLVM-LICENSE|FFmpeg-LICENSE|Xenia|BLOODIER_EDITION_LICENSE)\.txt|sdk_license\.rtf|"
        r"OFL\.txt|README\.md|INTEGRATION_CREDITS\.md|sdk_third_party_notices\.rtf|THIRD_PARTY\.txt|COPYING\.LGPLv2\.1)|"
        r"payload/((mods|dredd|game_files|setup_backend|rar_reader|disc_import|title_art|check_updates|incremental|build_game|overlays|build_native_options|"
        r"build_tu6_options|prepare_traffic_lod|extract_xdvdfs)\.py|(release|native_menu_sources|disc-manifest)\.json|"
        r"xui_format/(LICENSE|(__init__|edit|schema|xus|xur|xzp)\.py))|"
        r"compiler/(config/([a-z0-9_]+\.toml|game\.overrides)|include/(cpu/ppc_(context|ops|vmx)\.h|exports\.h|"
        r"freestanding/(cmath|csetjmp|cstdint|cstring|limits|type_traits))|"
        r"(clang|xex_recomp|lld-link)\.exe|LLVM-LICENSE\.txt|Crackdown\.lib|(msvcp140|vcruntime140(_1)?)\.dll)", name))


def audit(path, banned, art):
    windows = path.name.endswith(".zip")
    require(windows or path.name.endswith(".tar.gz"), f"Unsupported archive {path}")
    checksum = path.with_name(path.name + ".sha256")
    if checksum.is_file():
        require(checksum.read_bytes() == f"{sha256(path.read_bytes()).hexdigest()}  {path.name}\n".encode(),
                f"Invalid archive checksum or line ending for {path.name}")
    prefix = path.name.removesuffix(".zip" if windows else ".tar.gz") + "/"
    payload = "support/payload/" if windows else "payload/"
    reader = payload + ("archive.dll" if windows else "libarchive.so")
    notice = ("support/" if windows else "") + "licenses/libarchive/LICENSE.txt"
    required = {"recomplauncher.json", "assets/SETUP.txt", payload + "disc-manifest.json",
                reader, notice, payload + "rar_reader.py",
                payload + "setup_backend.py", payload + "overlays.py", payload + "build_game.py", payload + "title_art.py"}
    required |= WIN_APPS if windows else LINUX_APPS | {"linux/agency.png", "linux/skyline.svg"}
    required |= {"mods/Read me.txt", payload + "mods.py", payload + "dredd.py"}
    if not windows:
        required |= {"lib/libFAudio.so.0", "lib/libstb.so.0", "lib/libSDL2-2.0.so.0",
                     "licenses/native/libfaudio0.copyright", "licenses/native/libstb0.copyright",
                     "licenses/SDL2/LICENSE.txt"}
    actual, expected, seen, images = {}, {}, set(), Counter()
    total = 0
    for full, size, stream, executable in members(path, windows):
        name = full.removeprefix(prefix)
        require(full.startswith(prefix) and full.casefold() not in seen and
                all(part and not part.endswith((" ", ".")) and not re.search(r'[\\:*?"<>|\x00-\x1f]', part)
                    for part in full.split("/")), f"Unsafe or duplicate path {full}")
        seen.add(full.casefold())
        require(allowed(name, windows), f"Unexpected release file {full}")
        require(executable == (not windows and name in LINUX_APPS), f"Wrong executable mode {full}")
        total += size
        require(0 <= size <= 512 << 20 and total <= 2 << 30, f"Unexpected archive size at {full}")
        data = stream.read()
        require(len(data) == size, f"Truncated {full}")
        if name == "support/SHA256SUMS":
            for line in data.decode("utf-8").splitlines():
                digest, rel = line.split("  ", 1)
                require(rel not in expected and re.fullmatch("[a-f0-9]{64}", digest), f"Invalid checksum {line}")
                expected[rel] = digest
            continue
        digest = actual[name] = sha256(data).hexdigest()
        require(digest not in banned and not data.startswith((b"XEX2", b"XUIZ", b"DDS ", b"PIRS", b"LIVE")),
                f"Game content in {full}")
        if name == payload + "disc-manifest.json":
            require(digest == DISC, "Wrong supported disc inventory")
        if name == reader:
            require(data.startswith(b"MZ" if windows else b"\x7fELF") and b"archive_read_support_format_rar5" in data,
                    "Missing or incorrect RAR reader")
        if name == notice:
            require(data == (ROOT / "tools/licenses/libarchive-3.8.11/LICENSE.txt").read_bytes(), "Wrong libarchive notice")
        if name == "linux/agency.png":
            require(digest == LOGO, "Wrong Linux icon")
        if name == "linux/skyline.svg":
            require(data == (ROOT / name).read_bytes(), "Unrecognized Linux artwork")
        if name in WIN_APPS or name == "Crackdown":
            require(data.startswith(b"MZ" if windows else b"\x7fELF"), f"Invalid application {name}")
            images.update(check_images(name, data, art))
    require(required <= actual.keys(), f"Missing files {required - actual.keys()}")
    if expected != actual:
        bad = next(name for name in actual.keys() | expected.keys() if actual.get(name) != expected.get(name))
        raise ValueError(f"Missing or mismatched checksum for {bad}")
    print(f"PASS {path.name} | {len(actual)} file hashes | assets/SETUP.txt only | embedded PNGs {dict(images)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", nargs="+", type=Path)
    try:
        inputs = trusted_inputs()
        for archive in parser.parse_args().archives:
            audit(archive, *inputs)
    except (OSError, ValueError, EOFError, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.error(str(error))
