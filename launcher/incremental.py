"""Apply a verified standalone release from byte ranges or a platform archive."""
import argparse
from contextlib import contextmanager
from hashlib import sha256
from http.client import HTTPException, HTTPSConnection
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from check_updates import asset_response, verified_asset, install_asset, latest_release, release_info, update_index, version

REPO = "linkssy2/Crackdown-The-Agency-Edition"
PLATFORM = "Windows" if os.name == "nt" else "Linux"
PAYLOAD = "support/payload/" if os.name == "nt" else "payload/"
ROOT = HERE.parent.parent if HERE.parent.name == "support" and HERE.name == "payload" else HERE.parent
SUMS = "support/SHA256SUMS"
PREPARE = "support/.prepare-required"
EXECUTABLES = {"Crackdown", "Crackdown.sh", "linux/recomplauncher.sh",
               "compiler/xex_recomp", "compiler/clang++", "compiler/ld.lld"}
LIMIT = 1 << 20


class RollbackError(RuntimeError):
    """The staged backups are still needed for recovery."""


def require(ok, message="Invalid update metadata. Check for updates again."):
    if not ok:
        raise ValueError(message)


def progress(value, message):
    print(f"progress {value:.3f} {message}", flush=True)


@contextmanager
def download(path, size, span=None):
    """Accept only the requested bytes from the verified host or GitHub asset CDN."""
    headers = {"User-Agent": "AgencyEdition", "Accept-Encoding": "identity"}
    if span:
        first, count = span
        last = first + count - 1
        headers["Range"] = f"bytes={first}-{last}"
    with asset_response(path, headers, HTTPSConnection) as response:
        if span:
            require(response.status == 206 and
                    response.getheader("Content-Range") == f"bytes {first}-{last}/{size}",
                    "The server did not return the requested range. No full download attempted.")
        else:
            require(response.status == 200, "Could not download the release file.")
        require(response.length in (None, count if span else size), "Unexpected update size.")
        yield response


class Unavailable(ValueError):
    """The remote transfer failed before verification."""


def read(response, count, *, allow_eof=False):
    try:
        data = response.read(count)
    except (HTTPException, OSError) as error:
        raise Unavailable("Download interrupted. Retry the update.") from error
    if not data and not allow_eof:
        raise Unavailable("Incomplete download. Retry the update.")
    return data


def transfer(item, receive, target=None, span=None):
    # Retry only remote failures. Never overwrite a local error or bad digest.
    for attempt in range(2):
        try:
            with download(item["path"], item["size"], span) as response:
                return receive(response)
        except (HTTPException, Unavailable) as error:
            if target is not None:
                target.unlink(missing_ok=True)
            if attempt or "mirror" not in item:
                raise Unavailable("Download interrupted. Retry the update.") from error
            progress(.05, "Restarting download from the other host")
            item["path"] = item.pop("mirror")


def asset(release, name):
    item = verified_asset(release, name)
    require(item, f"Release file {name} unavailable. Check for updates again.")
    return item


def package_path(name, platform):
    # Only distribution files can be owned. Even a stale local checksum list must
    # never confer ownership of a save, settings, installed mod or disc directory.
    if not isinstance(name, str) or not name.isascii() or any(
            not part or part.endswith((" ", ".")) or PureWindowsPath(part).is_reserved()
            or re.search(r'[\\:*?"<>|~\x00-\x1f\x7f]', part) for part in name.split("/")):
        return False
    if name in {"assets/SETUP.txt", "mods/Read me.txt", "recomplauncher.json"}:
        return True
    if platform == "Windows":
        return (name in {"Crackdown Launcher.exe", "Play Crackdown.exe", "support/Read me.md", "game/Crackdown.exe"}
                or name.startswith(("game/compiler/", "support/licenses/", "support/payload/"))
                or bool(re.fullmatch(r"game/(avcodec-\d+|avutil-\d+|swresample-\d+|dxcompiler|dxil|"
                                     r"msvcp\d+(_atomic_wait)?|vcruntime\d+(_1)?)\.dll", name)))
    return name in EXECUTABLES or name in {"LINUX-LAUNCHER.md", "RECOMPLAUNCHER.md"} or name.startswith(
        ("linux/", "lib/", "compiler/", "licenses/", "payload/"))


def check_name(name, digest, seen, platform):
    require(package_path(name, platform) and name.casefold() not in seen and
            isinstance(digest, str) and re.fullmatch("[0-9a-f]{64}", digest),
            "Unexpected, duplicate or protected path in the package inventory.")
    seen.add(name.casefold())


def read_index(data, tag, platform):
    index = json.loads(data)
    require(isinstance(index, dict) and index.get("format") == 1 and index.get("repo") == REPO
            and index.get("platform") == platform and version(index.get("version")) == version(tag)
            and version(tag) and isinstance(index.get("asset"), str)
            and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", index["asset"])
            and type(index.get("size")) is int and 0 < index["size"] <= 2 << 30
            and isinstance(index.get("files"), list) and 0 < len(index["files"]) <= 4096)
    files, seen = {}, set()
    total = 0
    for row in index["files"]:
        require(isinstance(row, list) and len(row) == 5)
        name, digest, size, offset, packed = row
        check_name(name, digest, seen, platform)
        require(all(type(n) is int for n in (size, offset, packed)) and
                0 <= size <= 512 << 20 and offset >= 0 and 0 < packed <= size + LIMIT)
        total += size
        require(offset + packed <= index["size"] and total <= 2 << 30)
        files[name] = digest, size, offset, packed
    end = 0
    for _, _, offset, packed in sorted(files.values(), key=lambda row: row[2]):
        require(offset >= end)
        end = offset + packed
    check_required(files, platform)
    return index["asset"], index["size"], files


def check_required(files, platform):
    prefix = "support/payload/" if platform == "Windows" else "payload/"
    required = {"recomplauncher.json", prefix + "release.json", prefix + "setup_backend.py",
                prefix + "check_updates.py", "assets/SETUP.txt"}
    required |= {"Crackdown Launcher.exe", "Play Crackdown.exe", "game/Crackdown.exe",
                 prefix + "python/python.exe"} if platform == "Windows" else EXECUTABLES
    require(required <= files.keys(), "Incomplete update package.")


def fetch_index(release, tag, platform):
    name = update_index(platform)
    item = asset(release, name)
    require(item["size"] <= LIMIT)
    def index_bytes(response):
        data = read(response, item["size"] + 1)
        if len(data) < item["size"]:
            raise Unavailable("Incomplete index.")
        return data
    data = transfer(item, index_bytes)
    require(len(data) == item["size"] and item.get("digest") == "sha256:" + sha256(data).hexdigest(),
            "Release index failed SHA-256 verification.")
    filename, size, files = read_index(data, tag, platform)
    expected = (f"Crackdown-The-Agency-Edition-{tag[1:]}-Windows.zip" if platform == "Windows"
                else "Crackdown-Linux.update.bin")
    require(filename == expected, "Unexpected platform archive in release index.")
    archive = asset(release, filename)
    require(archive["size"] == size)
    return archive, files


def local(root, name):
    path = root / name
    require(path.resolve() == path and not path.is_symlink() and
            not getattr(path, "is_junction", lambda: False)(), f"Refusing redirected path {name}.")
    return path


def digest(path):
    try:
        info = path.stat()
    except FileNotFoundError:
        return None
    require(stat.S_ISREG(info.st_mode), f"Expected a regular file at {path}.")
    with path.open("rb") as stream:
        value = sha256()
        for chunk in iter(lambda: stream.read(LIMIT), b""):
            value.update(chunk)
        return value.hexdigest()


def checksums(data, platform):
    require(0 < len(data) <= LIMIT)
    entries, seen = {}, set()
    for line in data.decode("utf-8").splitlines():
        value, _, name = line.partition("  ")
        check_name(name, value, seen, platform)
        entries[name] = value
    return entries


def inventory(root, platform):
    source = SUMS if local(root, SUMS).exists() else "SHA256SUMS"
    with local(root, source).open("rb") as stream:
        data = stream.read(LIMIT + 1)
    old = checksums(data, platform)
    identity = ("support/" if platform == "Windows" else "") + "payload/release.json"
    require(identity in old and digest(local(root, identity)) == old[identity],
            "Installed release identity does not match its checksum list.")
    return old, (source, sha256(data).hexdigest())


def plan(root, files, platform):
    old, previous = inventory(root, platform)
    writes, obsolete = {}, {}
    old_names = {name.casefold(): name for name in old}
    for name, (wanted, *_) in files.items():
        require(package_path(name, platform))
        require(old_names.get(name.casefold(), name) == name, f"Conflicting filename case for {name}.")
        current = digest(local(root, name))
        if current == wanted:
            continue
        require(current is None or current == old.get(name),
                f"Local changes at {name}. Move the file aside before updating.")
        writes[name] = current
    for name in old.keys() - files.keys():
        if digest(local(root, name)) == old[name]:
            obsolete[name] = old[name]
    return writes, obsolete, previous


def unpack(response, target, row, report):
    expected, size, _, packed = row
    target.parent.mkdir(parents=True, exist_ok=True)
    inflater = zlib.decompressobj(-15)
    value = sha256()
    received = written = 0
    with target.open("xb") as output:
        while received < packed:
            block = read(response, min(128 << 10, packed - received))
            received += len(block)
            while block:
                raw = inflater.decompress(block, min(LIMIT, size - written + 1))
                written += len(raw)
                require(written <= size and not inflater.unused_data, "Invalid compressed file.")
                value.update(raw)
                output.write(raw)
                block = inflater.unconsumed_tail
            report(received)
        require(not read(response, 1, allow_eof=True) and inflater.eof and written == size and value.hexdigest() == expected,
                f"Download verification failed for {target.name}.")


def stage_files(stage, files, writes, archive, platform):
    total = sum(files[name][3] for name in writes)
    done = 0
    for name in writes:
        row = files[name]
        target = stage / "new" / name
        def report(received):
            progress(.1 + .8 * (done + received) / total, "Downloading " + name)
        transfer(archive, lambda response: unpack(response, target, row, report), target, row[2:])
        if platform == "Linux":
            target.chmod(0o755 if name in EXECUTABLES else 0o644)
        done += row[3]
    return done


def package_members(path, platform):
    if platform == "Windows":
        with zipfile.ZipFile(path) as archive:
            for item in archive.infolist():
                require(item.orig_filename == item.filename and not item.is_dir()
                        and stat.S_IFMT(item.external_attr >> 16) in (0, stat.S_IFREG)
                        and not item.external_attr & 0x400 and not item.flag_bits & 1
                        and item.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED))
                with archive.open(item) as stream:
                    yield item.filename, item.file_size, stream
    else:
        with tarfile.open(path, "r|gz") as archive:
            for item in archive:
                mode = 0o755 if item.name.partition("/")[2] in EXECUTABLES else 0o644
                require(item.isfile() and not item.linkname and not item.sparse and item.mode == mode)
                with archive.extractfile(item) as stream:
                    yield item.name, item.size, stream


def stage_package(stage, release, name, platform):
    item = asset(release, name)
    size = item["size"]
    archive = stage / name
    def receive(response):
        received, value = 0, sha256()
        with archive.open("xb") as output:
            while received < size:
                block = read(response, min(LIMIT, size - received))
                received += len(block)
                value.update(block)
                output.write(block)
                progress(.05 + .65 * received / size, f"Downloading {platform} package")
            require(received == size and not read(response, 1, allow_eof=True) and item["digest"] == "sha256:" + value.hexdigest(),
                    "Package download failed SHA-256 verification.")
        return received
    received = transfer(item, receive, archive)

    progress(.72, "Checking package files")
    prefix = name.removesuffix(".zip" if platform == "Windows" else ".tar.gz") + "/"
    files, seen, expected = {}, set(), None
    total = 0
    for full, length, stream in package_members(archive, platform):
        rel = full.removeprefix(prefix)
        total += length
        require(full.startswith(prefix) and 0 <= length <= 512 << 20 and total <= 2 << 30)
        if rel == SUMS:
            require(expected is None and length <= LIMIT)
            expected = checksums(stream.read(length + 1), platform)
            continue
        require(len(files) < 4096 and package_path(rel, platform) and rel.casefold() not in seen,
                "Unexpected, duplicate or protected file in the release archive.")
        seen.add(rel.casefold())
        if rel == PAYLOAD + "release.json":
            require(length <= 4096)
        target = stage / "new" / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("xb") as output:
            shutil.copyfileobj(stream, output, LIMIT)
        require(target.stat().st_size == length, "Incomplete package file.")
        if platform == "Linux":
            target.chmod(0o755 if rel in EXECUTABLES else 0o644)
        files[rel] = (digest(target), length, 0, 0)
    check_required(files, platform)
    require(expected == {n: row[0] for n, row in files.items()}, "Package file checksums do not match.")
    return {n: files[n] for n in expected}, received


def needs_prepare(names):
    return any(name in {"Crackdown", "game/Crackdown.exe"} or
               name.startswith(("compiler/", "game/compiler/")) or
               name.removeprefix("support/").startswith((
                   "payload/build_", "payload/overlays.py", "payload/prepare_traffic_lod.py",
                   "payload/native_menu_sources.json", "payload/xui_format/")) for name in names)


def commit(root, stage, platform, files, changes):
    writes, obsolete, (source, previous) = changes
    require(plan(root, files, platform) == changes, "Installed files changed. Check for updates again.")
    new = stage / "new"
    release = ("support/" if platform == "Windows" else "") + "payload/release.json"
    for name in writes:
        require(digest(local(new, name)) == files[name][0], f"Staged file changed at {name}.")
    # Publish the version and inventory last. Keep every replaced file until both succeed.
    updates = dict(writes)
    if needs_prepare(writes.keys() | obsolete.keys()) and not local(root, PREPARE).exists():
        (new / PREPARE).parent.mkdir(parents=True, exist_ok=True)
        (new / PREPARE).write_bytes(b"Prepare game files after updating.\n")
        updates[PREPARE] = None
    if release in updates:
        updates[release] = updates.pop(release)
    (new / SUMS).parent.mkdir(parents=True, exist_ok=True)
    (new / SUMS).write_bytes("".join(f"{row[0]}  {name}\n" for name, row in files.items()).encode())
    updates[SUMS] = previous if source == SUMS else None
    removals = dict(obsolete)
    if source != SUMS:
        removals[source] = previous
    journal = []
    try:
        for name, before in (removals | updates).items():
            target = local(root, name)
            require(digest(target) == before, f"Local file changed during update at {name}.")
            backup = stage / "old" / name
            if before is not None:
                backup.parent.mkdir(parents=True, exist_ok=True)
                if name in removals:
                    os.replace(target, backup)
                    journal.append((target, backup))
                    continue
                shutil.copy2(target, backup)
            target.parent.mkdir(parents=True, exist_ok=True)
            os.replace(new / name, target)
            journal.append((target, backup if before else None))
    except BaseException:
        errors = []
        for target, backup in reversed(journal):
            try:
                if backup is None:
                    target.unlink(missing_ok=True)
                else:
                    os.replace(backup, target)
            except OSError as error:
                errors.append(error)
        if errors:
            raise RollbackError(f"Rollback needs attention. Backups retained at {stage / 'old'}. {errors[0]}")
        raise


def wait_for_exit(pid):
    import ctypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.restype = ctypes.c_void_p
    handle = ctypes.c_void_p(kernel.OpenProcess(0x00100000, False, pid))  # SYNCHRONIZE
    if not handle:
        if ctypes.get_last_error() == 87:  # The launcher already exited.
            return
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        require(kernel.WaitForSingleObject(handle, 60000) == 0, "Close the launcher and retry the update.")
    finally:
        kernel.CloseHandle(handle)


def handoff(root, stage, pid, files, changes):
    # The active launcher and the embedded interpreter can both be in the diff.
    # Run out of a private interpreter copy only when the interpreter itself changes.
    python = Path(sys.executable)
    prefix = PAYLOAD + "python/"
    writes, obsolete, _ = changes
    if any(name.startswith(prefix) for name in writes.keys() | obsolete.keys()):
        old, _ = inventory(root, "Windows")
        for name in old:
            if name.startswith(prefix):
                src = local(root, name)
                require(digest(src) == old[name], f"Repair the bundled interpreter at {name} first.")
                dest = stage / "runner" / name[len(prefix):]
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(src, dest)
        python = stage / "runner/python.exe"
    worker = subprocess.Popen([str(python), "-I", "-B", str(Path(__file__).resolve()), "--finish"],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              cwd=root, creationflags=subprocess.CREATE_NO_WINDOW)
    with worker.stdout:
        with worker.stdin:
            worker.stdin.write(json.dumps([stage.name, pid, os.getpid(), files, changes]).encode())
        require(worker.stdout.readline().strip() == b"ready", "Could not start the update helper.")


def finish(root, exclusive):
    import ctypes
    name, pid, helper, files, changes = json.load(sys.stdin)
    require(re.fullmatch(r"\.agency-update-[a-z0-9_]{8}", name))
    stage = local(root, name)
    writes, obsolete, inventory_id = changes
    keep = False
    closed = False
    print("ready", flush=True)
    try:
        wait_for_exit(helper)
        if pid:
            wait_for_exit(pid)
        closed = True
        with exclusive(root):
            commit(root, stage, PLATFORM, files, (writes, obsolete, tuple(inventory_id)))
        if not pid:
            ctypes.windll.user32.MessageBoxW(None, "Update complete. Reopen the launcher.", "Crackdown", 0x40)
    except Exception as error:
        keep = isinstance(error, RollbackError)
        ctypes.windll.user32.MessageBoxW(None, str(error), "Crackdown update failed", 0x10)
    finally:
        if not keep:
            if (stage / "runner").is_dir():
                # The running copy still has its DLLs open until we exit.
                subprocess.Popen([str(root / PAYLOAD / "python/python.exe"), "-I", "-B", "-c",
                                  "import shutil,sys,time; time.sleep(2); shutil.rmtree(sys.argv[1])", str(stage)],
                                 cwd=root, creationflags=subprocess.CREATE_NO_WINDOW)
            else:
                shutil.rmtree(stage, ignore_errors=True)
    if pid and closed and not keep:
        subprocess.Popen([str(root / "Crackdown Launcher.exe")], cwd=root)


def install(root, tag, wait_pid=0):
    require(os.environ.get("RECOMPLAUNCHER") != "1" and not os.environ.get("RECOMPLAUNCHER_DATA"),
            "RecompLauncher manages updates for this installation.")
    require(os.environ.get("CRACKDOWN_APPIMAGE") != "1", "Replace the AppImage to update Crackdown.")
    progress(.01, "Checking release")
    repo, _, installed = release_info(local(root, PAYLOAD + "release.json"))
    require(repo == REPO, "Unrecognized standalone release.")
    release = latest_release(repo, installed, PLATFORM)
    require(release.get("tag_name") and (tag == "latest" or tag == release["tag_name"]) and
            version(release["tag_name"]) > installed, "No matching newer release. Check for updates again.")
    tag = release["tag_name"]
    source = install_asset(release, PLATFORM)
    require(source, "No verified update for this platform. Check for updates again.")
    stage = Path(tempfile.mkdtemp(prefix=".agency-update-", dir=root))
    keep = False
    try:
        indexed = source == update_index(PLATFORM)
        if indexed:
            archive, files = fetch_index(release, tag, PLATFORM)
        else:
            files, done = stage_package(stage, release, source, PLATFORM)
        progress(.05 if indexed else .85, "Verifying installed files")
        changes = plan(root, files, PLATFORM)
        writes, obsolete, _ = changes
        if indexed:
            done = stage_files(stage, files, writes, archive, PLATFORM)
        identity = PAYLOAD + "release.json"
        new_release = (stage / "new" if identity in writes else root) / identity
        repo, _, target = release_info(new_release)
        require(repo == REPO and target == version(tag), "Wrong version in downloaded files.")
        progress(.95, f"Verified {done:,} bytes. Updating {len(writes)} files and retiring {len(obsolete)}.")
        runtime = any(n.startswith(PAYLOAD + "python/") for n in writes.keys() | obsolete.keys())
        if os.name == "nt" and (wait_pid or runtime):
            handoff(root, stage, wait_pid, files, changes)
            keep = True
            return "restart" if wait_pid else "Finishing the update in a separate process."
        commit(root, stage, PLATFORM, files, changes)
        return f"Installed {tag}. Reopen the launcher and prepare game files if prompted."
    except RollbackError:
        keep = True
        raise
    finally:
        if not keep:
            shutil.rmtree(stage, ignore_errors=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_mutually_exclusive_group(required=True)
    actions.add_argument("--install", metavar="TAG")
    actions.add_argument("--finish", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--wait-pid", type=int, default=0)
    args = parser.parse_args()
    require(os.environ.get("RECOMPLAUNCHER") != "1" and not os.environ.get("RECOMPLAUNCHER_DATA"),
            "RecompLauncher manages updates for this installation.")
    require(os.environ.get("CRACKDOWN_APPIMAGE") != "1", "Replace the AppImage to update Crackdown.")
    require(HERE.name in ("payload", "Crackdown-Update"), "Run this in an extracted standalone package.")
    sys.path.insert(0, str(local(ROOT, PAYLOAD)))
    from setup_backend import exclusive
    if args.finish:
        finish(ROOT, exclusive)
    else:
        with exclusive(ROOT):
            print(install(ROOT, args.install, args.wait_pid), flush=True)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        main()
    except (OSError, ValueError, RuntimeError, HTTPException, RecursionError, zlib.error,
            EOFError, zipfile.BadZipFile, tarfile.TarError) as error:
        sys.exit(str(error) or "Could not verify the update. Check your installation and try again.")
