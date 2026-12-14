"""Inventory an Xbox disc and extract default.xex or all files, without changing it."""

import argparse
import ctypes
import errno
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile


SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
PARTITIONS = (0, 0xFD90000, 0x2080000, 0x18300000)
CHUNK = 1024 * 1024


def publish_noreplace(source, target):
    """Publish an owned temporary without overwrite or an exFAT hard-link requirement."""
    if os.name == "nt":
        os.rename(source, target)
    elif sys.platform.startswith("linux"):
        rename = getattr(ctypes.CDLL(None, use_errno=True), "renameat2", None)
        if rename is None:
            raise OSError(errno.ENOSYS, "Atomic no-replace rename is unavailable; choose a native Linux filesystem such as ext4", str(target))
        rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
        rename.restype = ctypes.c_int
        # AT_FDCWD, RENAME_NOREPLACE. Unsupported filesystems fail closed.
        if rename(-100, os.fsencode(source), -100, os.fsencode(target), 1):
            code = ctypes.get_errno()
            if code in (errno.EINVAL, errno.ENOSYS, errno.EOPNOTSUPP):
                raise OSError(code, "This filesystem does not support atomic no-replace publishing; choose a native Linux filesystem such as ext4", str(target))
            raise OSError(code, os.strerror(code), str(source), None, str(target))
    else:
        os.link(source, target)
        source.unlink()


def destination(root, relative):
    parts = relative.split("/")
    reserved = {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1, 10)), *(f"LPT{i}" for i in range(1, 10))}
    for part in parts:
        if (not part or part in (".", "..") or part.endswith((" ", "."))
                or any(ord(c) < 32 or c in '<>:"\\|?*' for c in part)
                or part.split(".")[0].upper() in reserved):
            raise ValueError(f"Unsafe output path: {relative!r}")
    target = root.joinpath(*parts).resolve()
    if not target.is_relative_to(root.resolve()):
        raise ValueError(f"Output path escapes extraction directory: {relative!r}")
    return target


def extract_file(source, entry, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    source.seek(entry["offset"])
    if target.exists():
        if not target.is_file() or target.stat().st_size != entry["size"]:
            raise FileExistsError(f"Refusing to replace different file: {target}")
        with target.open("rb") as existing:
            remaining = entry["size"]
            while remaining:
                chunk = source.read(min(CHUNK, remaining))
                if not chunk or chunk != existing.read(len(chunk)):
                    raise FileExistsError(f"Refusing to replace different file: {target}")
                digest.update(chunk)
                remaining -= len(chunk)
    else:
        with tempfile.NamedTemporaryFile(dir=target.parent, prefix=".xdvdfs-", delete=False) as output:
            temporary = Path(output.name)
            try:
                remaining = entry["size"]
                while remaining:
                    chunk = source.read(min(CHUNK, remaining))
                    if not chunk:
                        raise ValueError(f"Truncated source extent: {entry['path']}")
                    output.write(chunk)
                    digest.update(chunk)
                    remaining -= len(chunk)
                output.flush()
                os.fsync(output.fileno())
                output.close()
                publish_noreplace(temporary, target)
            finally:
                output.close()
                temporary.unlink(missing_ok=True)
    return digest.hexdigest()


def read_at(source, total, offset, size):
    if offset < 0 or size < 0 or offset + size > total:
        raise ValueError(f"Extent outside image: offset={offset}, size={size}")
    source.seek(offset)
    data = source.read(size)
    if len(data) != size:
        raise ValueError("Truncated image read")
    return data


def inventory(source, total):
    for base in PARTITIONS:
        offset = base + 32 * SECTOR
        if offset + SECTOR > total:
            continue
        volume = read_at(source, total, offset, SECTOR)
        if volume[:20] == MAGIC and volume[0x7EC:] == MAGIC:
            break
    else:
        raise ValueError("No XDVDFS descriptor at a known partition offset")
    root_sector, root_size = struct.unpack_from("<II", volume, 20)
    directories = [("", root_sector, root_size, 0)]
    seen_directories = set()
    paths = set()
    entries = []
    while directories:
        parent, sector, size, depth = directories.pop()
        if depth > 32 or size > 16 * 1024 * 1024:
            raise ValueError("Directory exceeds supported depth or size")
        if not size:
            continue
        if sector in seen_directories:
            raise ValueError("Repeated directory extent")
        seen_directories.add(sector)
        table = read_at(source, total, base + sector * SECTOR, size)
        pending, seen = [0], set()
        while pending:
            pos = pending.pop()
            if pos in seen:
                raise ValueError("Directory tree contains a repeated node")
            seen.add(pos)
            if pos + 14 > size:
                raise ValueError("Directory node outside table")
            left, right, child_sector, child_size, attributes, length = struct.unpack_from("<HHIIBB", table, pos)
            if left == 0xFFFF:
                continue
            if not length or pos + 14 + length > size:
                raise ValueError("Invalid directory name length")
            name = table[pos + 14:pos + 14 + length].decode("ascii")
            if name in (".", "..") or any(c in name for c in '/\\:\x00'):
                raise ValueError(f"Unsafe directory entry name: {name!r}")
            path = f"{parent}/{name}" if parent else name
            if path.casefold() in paths:
                raise ValueError(f"Duplicate path: {path}")
            paths.add(path.casefold())
            offset = base + child_sector * SECTOR
            if offset + child_size > total:
                raise ValueError(f"File extent outside image: {path}")
            is_dir = bool(attributes & 0x10)
            entries.append({"path": path, "offset": offset, "size": child_size, "directory": is_dir})
            if len(entries) > 100000:
                raise ValueError("Directory entry limit exceeded")
            if is_dir:
                directories.append((path, child_sector, child_size, depth + 1))
            pending.extend(child * 4 for child in (left, right) if child)
    return {"partition_offset": base, "root_sector": root_sector,
            "root_size": root_size, "entries": sorted(entries, key=lambda e: e["path"].casefold())}

