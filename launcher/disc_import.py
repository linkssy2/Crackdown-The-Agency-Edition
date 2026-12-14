"""Verify the supported XDVDFS disc or extracted files, optionally staging them."""
from contextlib import nullcontext
import hashlib
import json
import os
from pathlib import Path
import stat

try:
    import extract_xdvdfs as xdvdfs  # packaged beside this module
except ModuleNotFoundError:
    from tools import extract_xdvdfs as xdvdfs


MANIFEST_SHA256 = "d6f68e070acfc51801daf861148ac252381e8f4682943dafa885817820349111"


def _check_path(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"Redirected disc path: {path}")
    return info


def _iso_entries(image):
    entries = xdvdfs.inventory(image, os.fstat(image.fileno()).st_size)["entries"]
    return {item["path"].casefold(): item for item in entries if not item["directory"]}


def _folder_files(root, expected):
    # Resolve each directory once. Never descend into optional content or launcher data.
    children = {}
    for name, (size, _) in expected.items():
        path = root
        for part in name.split("/"):
            if path not in children:
                children[path] = {}
                for child in path.iterdir():
                    key = child.name.casefold()
                    if key in children[path]:
                        raise ValueError(f"Ambiguous filenames in {path}: {part}")
                    children[path][key] = child
            path = children[path].get(part.casefold())
            if path is None:
                raise ValueError(f"Missing disc file: {name}")
            info = _check_path(path)
        if not stat.S_ISREG(info.st_mode) or info.st_size != size:
            raise ValueError(f"Unexpected disc file type or size: {name}")
        yield name, path


def _transfer(stream, name, size, target=None):
    if target is not None:
        target.parent.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    with target.open("xb") if target is not None else nullcontext() as output:
        while size:
            chunk = stream.read(min(size, xdvdfs.CHUNK))
            if not chunk:
                raise ValueError(f"Truncated disc file: {name}")
            digest.update(chunk)
            if output is not None:
                output.write(chunk)
            size -= len(chunk)
    return digest.hexdigest()


def _verify_manifest(raw):
    if hashlib.sha256(raw).hexdigest() != MANIFEST_SHA256:
        raise ValueError("The Crackdown disc manifest is damaged or belongs to another build.")


def import_disc(source: Path, manifest: Path, destination: Path | None = None, progress=None):
    """Verify only or populate an empty staging directory owned and rolled back by the caller."""
    raw = manifest.read_bytes()
    _verify_manifest(raw)
    expected = json.loads(raw)
    if destination is not None:
        if not stat.S_ISDIR(_check_path(destination).st_mode) or any(destination.iterdir()):
            raise ValueError("Disc staging requires an empty directory.")
    mode = _check_path(source).st_mode
    if not (stat.S_ISDIR(mode) or stat.S_ISREG(mode)):
        raise ValueError("Select a disc image or an extracted game directory.")
    total = sum(size for size, _ in expected.values())
    done = 0
    with source.open("rb") if stat.S_ISREG(mode) else nullcontext() as image:
        if image is not None:
            entries = _iso_entries(image)
            if len(entries) != len(expected) or any(
                entries.get(name.casefold(), {}).get("size") != size for name, (size, _) in expected.items()
            ):
                raise ValueError("The disc image does not match the supported Crackdown release.")
            files = ((name, None) for name in sorted(expected, key=lambda n: entries[n.casefold()]["offset"]))
        else:
            files = _folder_files(source, expected)
        for name, path in files:
            size, digest = expected[name]
            if progress:
                progress(done / total, f"Verifying {name}")
            if image is not None:
                image.seek(entries[name.casefold()]["offset"])
            target = xdvdfs.destination(destination, name) if destination is not None else None
            with path.open("rb") if path is not None else nullcontext(image) as stream:
                if _transfer(stream, name, size, target) != digest:
                    raise ValueError(f"Disc SHA-256 mismatch: {name}")
            done += size
    if progress:
        progress(1.0, "Disc verified")


def _generate(iso, output):
    """Developer-only manifest regeneration. Never publish a manifest for an unknown disc."""
    files = {}
    with iso.open("rb") as image:
        for item in sorted(_iso_entries(image).values(), key=lambda e: e["offset"]):
            name = item["path"]
            if name.casefold() == "default.xex":
                name = "default.xex"
            image.seek(item["offset"])
            files[name] = [item["size"], _transfer(image, name, item["size"])]
    raw = (json.dumps(files, sort_keys=True, indent=2) + "\n").encode()
    _verify_manifest(raw)
    with output.open("xb") as handle:
        handle.write(raw)


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description="Regenerate the pinned disc manifest from your own ISO")
    parser.add_argument("iso", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    _generate(args.iso, args.output)
