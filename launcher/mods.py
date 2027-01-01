"""Install the optional Judge Dredd appearance for this release."""
from hashlib import sha256
from http.client import HTTPException, HTTPSConnection
from io import BytesIO
from pathlib import Path
import errno
import os
import sys
import tempfile
import time
import zipfile
import zlib

# Isolated Python on Windows does not put the script directory on sys.path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_updates import RELEASE, release_info
from dredd import DREDD_RESULTS as FILES, rebuild
from game_files import PACKS, asset_directory, data_root, verify_assets, verify_file
from setup_backend import ROOT, exclusive, local, prepared_build, xdvdfs

NAME = "judge-dredd"
FLAG = b"judge-dredd-v1\n"
ARCHIVE = "Crackdown-Judge-Dredd.zip"
ARCHIVE_TAG = "v0.1.9"
ZIP_SHA256 = "969a28dfa713c520859943fadeebda13083ec3462e5c69381c7937c3b1b78054"
LIMIT = 32 << 20


def release_path():
    try:
        repo, _, number = release_info(RELEASE)
    except (OSError, ValueError):
        return None
    if repo != "linkssy2/Crackdown-The-Agency-Edition" or number <= (0, 1, 2):
        return None
    return f"/linkssy4/crackdown-the-agency-edition/-/raw/release-assets/{ARCHIVE_TAG}/{ARCHIVE}?inline=false"


def download(path, report):
    host = "gitlab.com"
    deadline = time.monotonic() + 120
    client = HTTPSConnection(host, timeout=12)
    try:
        client.request("GET", path, headers={"User-Agent": "AgencyEdition", "Accept": "application/octet-stream"})
        response = client.getresponse()
        if response.status == 404:
            raise ValueError("GitLab could not find the Judge Dredd download. Try again later.")
        if response.status != 200:
            raise ValueError("GitLab could not serve the mod. Try again later.")
        size = response.length
        if size is not None and not 0 < size <= LIMIT:
            raise ValueError("Unexpected mod download size.")
        data = bytearray()
        while chunk := response.read1(1 << 17):
            if len(data) + len(chunk) > LIMIT or time.monotonic() > deadline:
                raise ValueError("Download limit exceeded. Please try again.")
            data.extend(chunk)
            report(.12 + .5 * len(data) / (size or LIMIT), "Downloading Judge Dredd")
        if size is not None and len(data) != size:
            raise ValueError("Incomplete download. Please try again.")
        return bytes(data)
    finally:
        client.close()


def unpack(data):
    if sha256(data).hexdigest() != ZIP_SHA256:
        raise ValueError("Judge Dredd failed the SHA-256 check. No changes made.")
    with zipfile.ZipFile(BytesIO(data)) as package:
        if (sorted(package.namelist()) != ["changes.bin", "recipe.json"] or
                sum(i.file_size for i in package.infolist()) > LIMIT):
            raise ValueError("Unexpected mod contents.")
        return package.read("recipe.json"), package.read("changes.bin")


def inspect(folder):
    """Never replace a directory that may contain someone else's files."""
    if not folder.exists():
        return "missing"
    allowed = {"base", "stream", "roster"}
    for item in folder.rglob("*"):
        name = local(item).relative_to(folder).as_posix()
        if name in allowed and item.is_dir():
            continue
        if name in (*FILES, "enabled") and item.is_file() and item.stat().st_nlink == 1:
            continue
        raise ValueError("Move unexpected files out of mods/judge-dredd before continuing.")
    flag = folder / "enabled"
    if flag.exists() and (flag.stat().st_size != len(FLAG) or flag.read_bytes() != FLAG):
        raise ValueError("Move the unrecognized enabled file out of mods/judge-dredd.")
    for name, (size, digest) in FILES.items():
        path = folder / name
        if not path.is_file() or path.stat().st_size != size:
            return "repair"
        with path.open("rb") as file:
            if sha256(file.read()).hexdigest() != digest:
                return "repair"
    return "enabled" if flag.exists() else "disabled"


def agent_pack(assets):
    # Prefer the original source when both are installed. An invalid sibling
    # must neither block the other pack nor be used to assemble the mod.
    for pack in PACKS[2:]:
        try:
            path = local(assets / pack[1])
            verify_file(path, pack)
            return path
        except (OSError, ValueError):
            continue
    raise ValueError("Judge Dredd needs Free-For-All or Four-Play. Install or repair either pack in DLC.")


def install(folder, path, assets, pack, report):
    report(.12, "Contacting GitLab")
    recipe, changes = unpack(download(path, report))
    report(.65, "Building the five Agent stages and portrait")
    outputs = rebuild(recipe, changes, local(assets / "global.dff"), local(assets / "Streaming/global.resblock"), pack)
    report(.90, "Verifying Judge Dredd")
    folder.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder.parent, prefix=".dredd-") as temp:
        stage = Path(temp)
        for name in FILES:
            dest = stage / name
            dest.parent.mkdir(exist_ok=True)
            dest.write_bytes(outputs[name])
        if inspect(stage) != "disabled":
            raise ValueError("Could not verify the staged mod. Check free disk space.")
        # Publish the flag last. During a repair, even an interrupted copy can only
        # leave an inactive, retryable installation. Never replace the user's folder.
        if inspect(local(folder)) not in ("missing", "repair"):
            raise ValueError("Mod status changed. Open Mods again.")
        folder.mkdir(exist_ok=True)
        (folder / "enabled").unlink(missing_ok=True)
        for name in FILES:
            dest = local(folder / name)
            dest.parent.mkdir(exist_ok=True)
            os.replace(stage / name, dest)


def manage(root, action, report):
    data = data_root(root)
    mods = local(data / "mods")
    folder = local(mods / NAME)
    state = inspect(folder)
    if action == "disable" and state == "enabled":
        (folder / "enabled").unlink()
        state = "disabled"
    if state != "enabled" and not prepared_build(root):
        return "unavailable|Prepare the game files before installing or enabling Judge Dredd."
    assets = local(asset_directory(data / "assets"))
    if action in ("install", "enable"):
        report(.05, "Checking game files and the Agent pack")
    try:
        verify_assets(assets)
        pack = agent_pack(assets)
    except (OSError, ValueError) as error:
        if action in ("install", "enable"):
            raise ValueError(str(error)) from error
        if state == "enabled":
            return "enabled|Inactive until the required files are restored. " + str(error)
        return "unavailable|" + str(error)
    if state == "enabled":
        return "enabled|Select Judge Dredd in Campaign under Browse Agent Appearance Options."
    if state != "disabled":
        path = release_path()
        if not path:
            return "unavailable|Judge Dredd will be available with the next compatible release."
        if action != "install":
            if state == "repair":
                return "repair|Mod files are missing or damaged. Reinstall to repair them."
            return "available|Download from GitLab and add Judge Dredd to the Agent roster."
        install(folder, path, assets, pack, report)
    elif action != "enable":
        return "disabled|Enable Judge Dredd to add him back to the Agent roster."
    with tempfile.TemporaryDirectory(dir=mods, prefix=".dredd-") as temp:
        flag = Path(temp) / "enabled"
        flag.write_bytes(FLAG)
        try:
            xdvdfs.publish_noreplace(flag, folder / "enabled")
        except OSError as error:
            # Some Linux mounts support hard links but not RENAME_NOREPLACE.
            # The same-filesystem link also refuses an existing destination.
            if os.name == "nt" or error.errno not in (errno.EINVAL, errno.ENOSYS, errno.EOPNOTSUPP):
                raise
            os.link(flag, folder / "enabled")
    return "enabled|Select Judge Dredd in Campaign under Browse Agent Appearance Options."


def perform(root, action, report):
    if action not in ("status", "install", "enable", "disable"):
        raise ValueError("Unknown mod action.")
    try:
        with exclusive(root):
            return manage(root, action, report)
    except (OSError, HTTPException, zipfile.BadZipFile, zlib.error, RuntimeError) as error:
        raise ValueError("Could not complete the mod request. Check your connection, disk space and folder access.") from error


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")
    try:
        if len(sys.argv) != 2:
            raise ValueError("Unknown mod action.")
        print(perform(ROOT, sys.argv[1], lambda value, msg: print(f"progress {value:.3f} {msg}", flush=True)))
    except ValueError as error:
        sys.exit(str(error))
