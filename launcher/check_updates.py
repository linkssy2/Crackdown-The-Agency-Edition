"""Read the published GitHub releases for a configured standalone build."""
from http.client import HTTPSConnection, HTTPException
import json
import os
from pathlib import Path
import re
import sys

RELEASE = Path(__file__).with_name("release.json")
LIMIT = 1024 * 1024


def version(tag):
    if isinstance(tag, str) and re.fullmatch(r"v?(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){1,2}", tag):
        parts = tuple(map(int, tag.removeprefix("v").split(".")))
        return parts + (0,) * (3 - len(parts))


def release_info(path):
    return parse_release(path.read_text(encoding="utf-8"))


def parse_release(text):
    info = json.loads(text)
    if not isinstance(info, dict) or set(info) != {"repo", "version"}:
        raise ValueError
    repo, current = info.get("repo"), info.get("version")
    installed = version(current)
    if not installed or not isinstance(repo, str) or not re.fullmatch(
            r"[a-zA-Z0-9][a-zA-Z0-9-]{0,38}/(?!\.{1,2}$)[a-zA-Z0-9_.-]{1,100}", repo):
        raise ValueError

    return repo, current, installed


def latest_release(repo):
    # A direct connection keeps this anonymous and never follows redirects.
    client = HTTPSConnection("api.github.com", timeout=8)
    try:
        client.request("GET", f"/repos/{repo}/releases?per_page=100",
                       headers={"Accept": "application/vnd.github+json", "User-Agent": "AgencyEdition"})
        response = client.getresponse()
        if response.status != 200:
            raise HTTPException
        data = response.read(LIMIT + 1)
    finally:
        client.close()
    if len(data) > LIMIT:
        raise ValueError
    rows = json.loads(data)
    if not isinstance(rows, list):
        raise ValueError
    latest, release = None, None
    for row in rows:
        if not isinstance(row, dict) or type(row.get("draft")) is not bool:
            raise ValueError
        if row["draft"] or row.get("prerelease") or not row.get("published_at"):
            continue
        if not isinstance(row["published_at"], str) or not isinstance(row.get("tag_name"), str):
            raise ValueError
        candidate = version(row.get("tag_name"))
        if candidate and (latest is None or candidate > latest):
            latest, release = candidate, row
    return release


def update_index(platform):
    return f"Crackdown-{platform}.update.json"


def install_asset(release, platform):
    """Prefer a range index. A published platform archive also works on its own."""
    assets = release.get("assets")
    tag = release.get("tag_name")
    if not isinstance(assets, list) or not version(tag):
        return None
    index = update_index(platform)
    suffix = "Windows.zip" if platform == "Windows" else "Linux-experimental.tar.gz"
    package = f"Crackdown-The-Agency-Edition-{tag.removeprefix('v')}-{suffix}"
    for name in (index, package):
        matches = [a for a in assets if isinstance(a, dict) and a.get("name") == name]
        if not matches:
            continue
        item = matches[0]
        size = item.get("size")
        if (len(matches) == 1 and item.get("state") == "uploaded"
                and re.fullmatch(r"sha256:[0-9a-f]{64}", str(item.get("digest")))
                and type(size) is int and 0 < size <= (LIMIT if name == index else 2 << 30)):
            return name
        # A damaged or incomplete index must never trigger a full download.
        return None
    return None


def check():
    if os.environ.get("RECOMPLAUNCHER") == "1" or os.environ.get("RECOMPLAUNCHER_DATA"):
        return "RecompLauncher manages updates for this installation."
    if os.environ.get("CRACKDOWN_APPIMAGE") == "1":
        return "Replace the AppImage to update Crackdown."
    try:
        repo, current, installed = release_info(RELEASE)
    except FileNotFoundError:
        return "Update checks will be available after the first GitHub release."
    release = latest_release(repo)
    if release is None:
        return "No numbered GitHub release has been published yet."
    tag = release["tag_name"]
    if version(tag) > installed:
        if install_asset(release, "Windows" if os.name == "nt" else "Linux"):
            return "update|" + tag
        return f"Version {tag.removeprefix('v')} is available. https://github.com/{repo}/releases/tag/{tag}"
    return f"Version {current.removeprefix('v')} is up to date."


def main():
    try:
        print(check())
    except (ValueError, OSError, HTTPException, RecursionError):
        print("Could not check GitHub releases. Check your connection and release settings, then try again.")
        return 1
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
