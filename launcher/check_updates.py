"""Choose a verified standalone update across GitHub and GitLab."""
from contextlib import contextmanager
from datetime import datetime, timezone
from http.client import HTTPSConnection, HTTPException
import json
import os
from email.utils import parsedate_to_datetime
from pathlib import Path
import queue
import tempfile
import threading
import time
from urllib.parse import urlsplit
import re
import sys

# Keep the manager profile identity independent of the standalone update host.
PROFILE = "linkssy2/Crackdown-The-Agency-Edition"
CACHE_NAME = "AgencyEdition"
PROJECT = "linkssy4/crackdown-the-agency-edition"
API = "/api/v4/projects/90893319"
AGENT = "Crackdown-Launcher"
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


# The UI starts a fresh checker process on each click. Honor a server's cooldown
# across those processes, even if the other repository is still responding.
def retry_after(host, header=None):
    directory = os.getenv("LOCALAPPDATA" if os.name == "nt" else "XDG_CACHE_HOME")
    try:
        folder = (Path(directory) if directory else Path.home() / ".cache") / CACHE_NAME
        path = folder / (host + ".retry")
        if header is None:
            with path.open("rt", encoding="ascii") as stream:
                return float(stream.read(32)) > time.time()
        if not isinstance(header, str):
            return False
        deadline = time.time() + int(header) if header.isdigit() else parsedate_to_datetime(header).timestamp()
        folder.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=folder, mode="w", delete=False) as stream:
            stream.write(str(deadline))
        os.replace(stream.name, path)
    except (OSError, ValueError, TypeError, OverflowError, RuntimeError):
        pass
    return False


def both_hosts(lookup):
    # Bound the entire check, including DNS and metadata, below the UI timeout.
    done = queue.Queue()
    def worker(host):
        try:
            if retry_after(host):
                raise TimeoutError()
            result = lookup(host)
        except (OSError, ValueError, TypeError, HTTPException, RecursionError):
            result = None
        done.put((host, result))

    pending = {"GitLab", "GitHub"}
    results = {}
    deadline = time.monotonic() + 10
    for host in sorted(pending):
        threading.Thread(target=worker, args=(host,), daemon=True).start()
    for _ in range(2):
        try:
            host, result = done.get(timeout=max(0, deadline - time.monotonic()))
        except queue.Empty:
            break
        if result is not None:
            pending.remove(host)
            results[host] = result
    if not results:
        raise ValueError("Check unavailable. Please retry later.")
    return results, (" " + next(iter(pending)) + " unavailable. Partial results.") if pending else ""


def github_asset(row, name):
    matches = [a for a in row["assets"] if isinstance(a, dict) and a.get("name") == name]
    if len(matches) != 1:
        raise ValueError("Missing or ambiguous GitHub asset.")
    item = matches[0]
    tag = row["tag_name"]
    url = f"https://github.com/{PROFILE}/releases/download/{tag}/{name}"
    size, digest = item.get("size"), item.get("digest")
    if (item.get("browser_download_url") != url or item.get("state") != "uploaded"
            or type(size) is not int or not 0 < size <= 2 << 30 or not isinstance(digest, str)
            or not re.fullmatch("sha256:[0-9a-f]{64}", digest)):
        raise ValueError("Invalid GitHub asset or SHA-256.")
    return dict(name=name, url=url, size=size, digest=digest)


def github_cdn(url):
    if not isinstance(url, str):
        return False
    parts = urlsplit(url)
    return (parts.scheme == "https" and not parts.fragment and
            parts.netloc in {"release-assets.githubusercontent.com", "objects.githubusercontent.com"})


def asset_path(url, tag, name):
    if (not isinstance(url, str) or not version(tag) or not tag.startswith("v")
            or not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,160}", name)):
        raise ValueError("Invalid update link.")
    prefix = f"/{PROJECT}/-/raw/"
    suffix = f"/{tag}/{name}?inline=false"
    match = re.fullmatch(re.escape("https://gitlab.com" + prefix) + "([a-f0-9]{40})" + re.escape(suffix), url)
    if not match:
        raise ValueError("Unexpected GitLab release URL.")
    return prefix + match[1] + suffix, match[1]


def source_asset(release, name):
    cached = release.get("verified")
    if cached and cached["name"] == name:
        return cached
    if isinstance(release.get("assets"), list):
        item = github_asset(release, name)
        return dict(item, path=item["url"])
    tag = release["tag_name"]
    assets = release.get("assets")
    if not isinstance(assets, dict) or not isinstance(assets.get("links"), list):
        return None
    matches = [a for a in assets["links"] if isinstance(a, dict) and a.get("name") == name]
    if len(matches) != 1:
        return None
    path, commit = asset_path(matches[0].get("url"), tag, name)
    data = gitlab(f"{API}/repository/files/{tag}%2F{name}/raw?ref={commit}&lfs=false", 1024)
    pointer = re.fullmatch(rb"version https://git-lfs\.github\.com/spec/v1\noid sha256:([a-f0-9]{64})\nsize ([1-9][0-9]{0,9})\n", data)
    if pointer and int(pointer[2]) <= 2 << 30:
        return dict(name=name, url=matches[0]["url"], path=path, size=int(pointer[2]),
                    digest="sha256:" + pointer[1].decode("ascii"))


def fetch(host, path, limit):
    # Direct, anonymous HTTPS. Reject redirects and oversized responses.
    client = HTTPSConnection(host, timeout=8)
    try:
        client.request("GET", path, headers={"User-Agent": AGENT, "Accept-Encoding": "identity"})
        response = client.getresponse()
        if response.status != 200:
            header = response.getheader("Retry-After")
            if header:
                retry_after("GitLab" if host == "gitlab.com" else "GitHub", header)
            raise HTTPException
        data = response.read(limit + 1)
    finally:
        client.close()
    if len(data) > limit:
        raise ValueError
    return data


def gitlab(path, limit):
    return fetch("gitlab.com", path, limit)


def github(path, limit):
    return fetch("api.github.com", path, limit)


@contextmanager
def asset_response(path, headers, connect=HTTPSConnection, method="GET"):
    github_source = path.startswith("https://")
    if github_source:
        if not path.startswith(f"https://github.com/{PROFILE}/releases/download/"):
            raise ValueError("Unexpected GitHub download URL.")
        path = urlsplit(path).path
    timeout = 8 if method == "HEAD" else 20
    client = connect("github.com" if github_source else "gitlab.com", timeout=timeout)
    connected = False
    try:
        client.request(method, path, headers=headers)
        response = client.getresponse()
        if github_source and response.status in (301, 302, 303, 307, 308):
            location = response.getheader("Location")
            if not github_cdn(location):
                raise ValueError("Unexpected GitHub redirect.")
            client.close()
            url = urlsplit(location)
            client = connect(url.netloc, timeout=timeout)
            client.request(method, url.path + ("?" + url.query if url.query else ""), headers=headers)
            response = client.getresponse()
        if response.status >= 400:
            header = response.getheader("Retry-After")
            if header:
                retry_after("GitHub" if github_source else "GitLab", header)
            raise HTTPException("Release unavailable. Please retry later.")
        connected = True
        yield response
    except OSError as error:
        if connected:
            raise
        raise HTTPException("Release unavailable. Please retry later.") from error
    finally:
        client.close()


def asset_names(release):
    assets = release.get("assets")
    if isinstance(assets, dict):
        assets = assets.get("links")
    if not isinstance(assets, list):
        return set()
    return {a["name"] for a in assets if isinstance(a, dict) and isinstance(a.get("name"), str)}


def update_index(platform):
    return f"Crackdown-{platform}.update.json"


def candidates(tag, platform):
    stem = f"Crackdown-The-Agency-Edition-{tag[1:]}-"
    if platform == "Windows":
        return update_index(platform), stem + "Windows.zip"
    if platform == "Linux":
        image = stem + "Linux-x86_64.AppImage"
        if os.environ.get("CRACKDOWN_APPIMAGE") == "1":
            return (image,)
        return image, update_index(platform), stem + "Linux-experimental.tar.gz"
    raise ValueError("Unsupported update platform.")


def select_release(host, platform, installed):
    rows = json.loads(gitlab(API + "/releases?per_page=30", LIMIT) if host == "GitLab"
                      else github(f"/repos/{PROFILE}/releases?per_page=30", LIMIT))
    if not isinstance(rows, list):
        raise ValueError
    latest, release = None, {}
    now = datetime.now(timezone.utc)
    for row in rows:
        if not isinstance(row, dict):
            raise ValueError
        tag = row.get("tag_name")
        candidate = version(tag)
        if not candidate or not tag.startswith("v") or row.get("upcoming_release", False) is not False:
            continue
        if host == "GitHub":
            url = f"https://github.com/{PROFILE}/releases/tag/{tag}"
            if (row.get("draft") is not False or row.get("prerelease") is not False or
                    row.get("html_url") != url or not isinstance(row.get("assets"), list)):
                continue
            stamp = row.get("published_at")
        else:
            url = f"https://gitlab.com/{PROJECT}/-/releases/{tag}"
            links = row.get("_links")
            if (row.get("upcoming_release") is not False or row.get("draft", False) is not False
                    or row.get("prerelease", False) is not False or not isinstance(links, dict)
                    or links.get("self") != url or not isinstance(row.get("assets"), dict)):
                continue
            stamp = row.get("released_at")
        if not isinstance(stamp, str):
            continue
        try:
            published = datetime.fromisoformat(stamp.replace("Z", "+00:00"))
            if published.tzinfo is None or published > now:
                continue
        except (ValueError, OverflowError):
            continue
        names = asset_names(row)
        name = next((n for n in candidates(tag, platform) if n in names), None)
        if name and (latest is None or candidate > latest):
            latest = candidate
            release = dict(tag_name=tag, assets=row["assets"], page=url, name=name)
    if latest and latest > installed:
        item = source_asset(release, release["name"])
        if not item or (release["name"] == update_index(platform) and item["size"] > LIMIT):
            raise ValueError("Invalid release metadata.")
        release["verified"] = item
        if item["name"].endswith(".AppImage"):
            with asset_response(item["path"], {"User-Agent": AGENT}, HTTPSConnection, "HEAD") as response:
                if response.status != 200 or int(response.getheader("Content-Length", -1)) != item["size"]:
                    raise ValueError("Unavailable AppImage.")
    return release


def latest_release(repo, installed, platform):
    if repo != PROFILE:
        raise ValueError("Unexpected release project.")
    results, warning = both_hosts(lambda host: select_release(host, platform, installed))
    def priority(host):
        row = results[host]
        if not row:
            return (), 0, False
        tag = row["tag_name"]
        return version(tag), -candidates(tag, platform).index(row["name"]), host == "GitLab"
    best = max(results, key=priority)
    selected = results[best]
    selected["warning"] = warning
    for host, other in results.items():
        if host != best and "verified" in selected and other.get("tag_name") == selected["tag_name"]:
            selected["other"] = other
            verified_asset(selected, selected["name"])
    return selected


def verified_asset(release, name):
    primary = source_asset(release, name)
    other = release.get("other")
    if not primary or not other or name not in asset_names(other):
        return primary
    try:
        alternate = source_asset(other, name)
    except (HTTPException, OSError):
        return primary
    if not alternate or (primary["size"], primary["digest"]) != (alternate["size"], alternate["digest"]):
        raise ValueError("Conflicting release checksums or sizes. Check again later.")
    return dict(primary, mirror=alternate["path"])


def install_asset(release, platform):
    """Prefer the range index when present. Never fall back after a bad index."""
    names = asset_names(release)
    for name in candidates(release["tag_name"], platform):
        if name in names:
            if name.endswith(".AppImage"):
                return None
            item = verified_asset(release, name)
            if item and (name != update_index(platform) or item["size"] <= LIMIT):
                return name
            return None


def check():
    if os.environ.get("RECOMPLAUNCHER") == "1" or os.environ.get("RECOMPLAUNCHER_DATA"):
        return "RecompLauncher manages updates for this installation."
    try:
        repo, current, installed = release_info(RELEASE)
    except FileNotFoundError:
        return "Update checks will be available after the first release."
    platform = "Windows" if os.name == "nt" else "Linux"
    release = latest_release(repo, installed, platform)
    warning = release["warning"]
    if "verified" in release:
        tag = release["tag_name"]
        if release["name"].endswith(".AppImage"):
            return f"Replace the AppImage with {tag} from {release['page']}" + warning
        return "update|" + tag + ("|" + warning.strip() if warning else "")
    if warning:
        return "No update found." + warning
    if "tag_name" not in release:
        return "No numbered release has been published for this platform yet."
    return f"Version {current.removeprefix('v')} is up to date."


def main():
    try:
        print(check())
    except (ValueError, OSError, HTTPException, RecursionError) as error:
        print(str(error) if str(error).startswith("Conflicting release") else
              "Check unavailable. Check your connection and release settings, then retry.")
        return 1
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())

