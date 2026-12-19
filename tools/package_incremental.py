"""Index a reviewed standalone release for per-file HTTP range downloads."""
import argparse
from contextlib import ExitStack, nullcontext
from hashlib import sha256
import json
from pathlib import Path, PureWindowsPath
import re
import struct
import sys
import tarfile
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_release import LINUX_APPS, allowed, members, require
from check_updates import parse_release, update_index

SUMS = "support/SHA256SUMS"
LOCAL = struct.Struct("<4s2xHH4xIIIHH")


def zip_ranges(archive):
    # The local extra field can differ from the one in the central directory.
    # Our Windows packager writes seekable ZIPs without data descriptors.
    ranges = {}
    with archive.open("rb") as raw, zipfile.ZipFile(raw) as package:
        for entry in package.infolist():
            if entry.filename.endswith("/" + SUMS):
                continue
            raw.seek(entry.header_offset)
            header = raw.read(LOCAL.size)
            require(len(header) == LOCAL.size, "Truncated ZIP header")
            signature, flags, method, crc, packed, size, name, extra = LOCAL.unpack(header)
            offset = raw.tell() + name + extra
            require(signature == b"PK\x03\x04" and flags == entry.flag_bits == 0 and
                    method == entry.compress_type == zipfile.ZIP_DEFLATED and crc == entry.CRC and
                    size == entry.file_size and packed == entry.compress_size > 0 and
                    offset + packed <= package.start_dir, f"Unsupported ZIP layout for {entry.filename}")
            ranges[entry.filename] = offset, packed
    return ranges


def index_files(archive, blob):
    windows = blob is None
    ranges = zip_ranges(archive) if windows else {}
    release = ("support/" if windows else "") + "payload/release.json"
    total, seen, rows = 0, set(), {}
    identity = checksums = prefix = None
    for full, size, stream, executable in members(archive, windows):
        folder, _, name = full.partition("/")
        if prefix is None:
            prefix = folder
        require(folder == prefix and full.casefold() not in seen and allowed(name, windows) and
                all(part and not part.endswith((" ", ".")) and not PureWindowsPath(part).is_reserved()
                    and not re.search(r'[\\:*?"<>|\x00-\x1f]', part) for part in full.split("/")),
                f"Unexpected or duplicate release path {full}")
        seen.add(full.casefold())
        total += size
        require(0 <= size <= 512 << 20 and total <= 2 << 30 and len(seen) <= 4096,
                f"Release size limit exceeded at {full}")
        require(executable == (not windows and name in LINUX_APPS), f"Wrong executable mode for {full}")
        if name == SUMS:
            require(size <= 1 << 20, "Oversized checksum list")
            checksums = stream.read().decode("utf-8")
            continue
        if name == release:
            require(size <= 4096, "Oversized release metadata")
        if windows:
            offset, packed = ranges[full]
        else:
            # A tar.gz has a shared compression history. Give each file its own stream.
            offset = blob.tell()
            encoder = zlib.compressobj(wbits=-15)
        digest = sha256()
        count = 0
        for data in iter(lambda: stream.read(1 << 20), b""):
            count += len(data)
            digest.update(data)
            if name == release:
                identity = parse_release(data.decode("utf-8"))
            if not windows:
                blob.write(encoder.compress(data))
        require(count == size, f"Truncated release file {full}")
        if not windows:
            blob.write(encoder.flush())
            packed = blob.tell() - offset
        rows[name] = [name, digest.hexdigest(), size, offset, packed]

    require(identity and checksums, "Missing release metadata or checksum list")
    ordered = []
    for line in checksums.splitlines(keepends=True):
        name = line.removesuffix("\n").partition("  ")[2]
        row = rows.pop(name, None)
        require(row and line == f"{row[1]}  {name}\n", f"Unexpected or mismatched checksum for {name}")
        ordered.append(row)
    require(not rows, "Incomplete checksum list")
    return identity, ordered


def build(archive: Path, output: Path) -> Path:
    windows = archive.name.endswith(".zip")
    require(windows or archive.name.endswith(".tar.gz"), "Expected a Windows ZIP or Linux tar.gz")
    platform = "Windows" if windows else "Linux"
    asset = archive if windows else output / "Crackdown-Linux.update.bin"
    target = output / update_index(platform)
    require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", asset.name), "Unsafe release asset name")
    output.mkdir(parents=True, exist_ok=True)
    with ExitStack() as rollback:
        with (nullcontext() if windows else asset.open("xb")) as blob:
            if not windows:
                rollback.callback(asset.unlink)
            (repo, version, _), rows = index_files(archive, blob)
        index = dict(format=1, platform=platform, repo=repo, version=version,
                     asset=asset.name, size=asset.stat().st_size, files=rows)
        with target.open("x", encoding="utf-8", newline="\n") as file:
            rollback.callback(target.unlink)
            json.dump(index, file, separators=(",", ":"))
            file.write("\n")
        rollback.pop_all()
    return target


def bootstrap(output):
    """Older launchers can check for releases but cannot install them."""
    source = Path(__file__).resolve().parents[1] / "launcher"
    files = {name: (source / name).read_bytes() for name in ("check_updates.py", "incremental.py")}
    files["Update Windows.cmd"] = (
        '@echo off\r\ncd /d "%~dp0.." || exit /b 1\r\n'
        'echo Close the game and launcher. This installs the latest stable incremental update.\r\n'
        'choice /m "Continue"\r\nif not "%errorlevel%"=="1" exit /b 0\r\n'
        '"support\\payload\\python\\python.exe" -I -B "Crackdown-Update\\incremental.py" --install latest\r\n'
        'pause\r\n').encode()
    files["Update Linux.sh"] = (
        '#!/bin/sh\nset -eu\ncd "$(dirname "$0")/.."\n'
        'exec python3 -I -B Crackdown-Update/incremental.py --install latest\n').encode()
    output.mkdir(parents=True, exist_ok=True)
    target = output / "Crackdown-Update.zip"
    with ExitStack() as rollback:
        file = target.open("xb")
        rollback.callback(target.unlink)
        with file, zipfile.ZipFile(file, "w") as archive:
            for name, data in files.items():
                item = zipfile.ZipInfo("Crackdown-Update/" + name)
                item.create_system = 3
                item.external_attr = (0o100755 if name.endswith(".sh") else 0o100644) << 16
                archive.writestr(item, data, compress_type=zipfile.ZIP_DEFLATED)
        rollback.pop_all()
    return target


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("archive", type=Path, nargs="?")
    mode.add_argument("--bootstrap", action="store_true", help="Build the one-time updater for older versions")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        print(bootstrap(args.output) if args.bootstrap else build(args.archive, args.output))
    except (OSError, ValueError, EOFError, tarfile.TarError, zipfile.BadZipFile, zlib.error) as error:
        parser.error(str(error) or "Invalid release metadata")
