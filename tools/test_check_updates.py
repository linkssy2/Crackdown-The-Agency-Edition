"""Exercise standalone update checks using local metadata and a fake HTTPS client."""
from contextlib import redirect_stdout
from io import StringIO
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "launcher"))
import check_updates as updates

PROJECT = "https://gitlab.com/linkssy4/crackdown-the-agency-edition"
API = "/api/v4/projects/90893319"
COMMIT = "1a" * 20


def release(tag, *assets, **fields):
    return dict(tag_name=tag, upcoming_release=False, released_at="2025-01-02T00:00:00.000Z",
                _links={"self": f"{PROJECT}/-/releases/{tag}"}, assets={"links": list(assets)}) | fields


def link(tag, name):
    return dict(name=name, url=f"{PROJECT}/-/raw/{COMMIT}/{tag}/{name}?inline=false")


def pointer(size=256, digest="a" * 64):
    return f"version https://git-lfs.github.com/spec/v1\noid sha256:{digest}\nsize {size}\n".encode()


class ReleaseChecks(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.config = Path(folder.name) / "release.json"
        self.config.write_text('{"repo":"linkssy2/Crackdown-The-Agency-Edition","version":"0.9.0"}')
        for guard in (patch.object(updates, "RELEASE", self.config),
                      patch.dict(os.environ, RECOMPLAUNCHER="0", RECOMPLAUNCHER_DATA="", CRACKDOWN_APPIMAGE="")):
            guard.start()
            self.addCleanup(guard.stop)
        guard = patch.object(updates, "HTTPSConnection")
        self.connect = guard.start()
        self.addCleanup(guard.stop)
        guard = patch.object(updates, "github", side_effect=TimeoutError)
        self.github = guard.start()
        self.addCleanup(guard.stop)
        self.client = self.connect.return_value
        self.response = self.client.getresponse.return_value
        self.response.status = 200

    def run_check(self, expected=0):
        output = StringIO()
        with redirect_stdout(output):
            self.assertEqual(updates.main(), expected)
        self.assertEqual(len(output.getvalue().splitlines()), 1)
        return output.getvalue().strip()

    def test_managed_and_unconfigured_stay_offline(self):
        os.environ["RECOMPLAUNCHER"] = "1"
        self.assertIn("RecompLauncher", self.run_check())
        del os.environ["RECOMPLAUNCHER"]
        with patch.dict(os.environ, RECOMPLAUNCHER_DATA="managed"):
            self.assertIn("RecompLauncher", self.run_check())
        self.config.unlink()
        self.assertIn("first release", self.run_check())
        self.connect.assert_not_called()
        self.github.assert_not_called()

    def test_release_identity_in_both_packages(self):
        import package_linux as packaging
        root = self.config.parent
        (root / "linux").mkdir()
        (root / "launcher").mkdir()
        release = root / "launcher/release.json"
        with patch.object(packaging, "ROOT", root):
            for windows, base in ((True, "support/payload/"), (False, "payload/")):
                manifest = root / "recomplauncher.json"
                program = ["Crackdown-The-Agency-Edition-0.9.0-Linux-x86_64.AppImage",
                           "Play Crackdown.exe", "linux/recomplauncher.sh"]
                profile = dict(format=1, prepare=dict(program=program), start=dict(program=program))
                manifest.write_text(json.dumps(profile))
                name = manifest.name
                self.assertNotIn(base + "release.json", dict(packaging.payload(windows)))
                with packaging.package_stream(name, manifest) as stream:
                    self.assertEqual(stream.read(), manifest.read_bytes())
                release.write_bytes(self.config.read_bytes())
                files = dict(packaging.payload(windows))
                self.assertEqual(files[base + "release.json"], release)
                with packaging.package_stream(name, files[name]) as stream:
                    self.assertEqual(stream.read(), manifest.read_bytes())
                self.assertEqual(json.loads(manifest.read_bytes()), profile)
                manifest.write_text(json.dumps(dict(profile, start={"program": ["stale.AppImage"]})))
                with self.assertRaisesRegex(ValueError, "program names"):
                    packaging.package_stream(name, manifest)
                for repo in (updates.PROFILE, "another/project", None):
                    manifest.write_text(json.dumps(dict(profile, repo=repo)))
                    with self.assertRaisesRegex(ValueError, "must omit repo"):
                        packaging.package_stream(name, manifest)
                release.write_text('{"repo":"team/agency","version":"0.9","token":"unexpected"}')
                with self.assertRaises(ValueError):
                    list(packaging.payload(windows))
                release.unlink()

    def test_bad_identity_stays_offline(self):
        for repo, version in [("owner/..", "1.0"), ("team/agency?token=x", "0.1.0"),
                              ("team/agency", "v0.9.0-rc1"), ("team/other/path", "0.1"), ("team/agency", "0.9")]:
            self.config.write_text(json.dumps(dict(repo=repo, version=version)))
            self.run_check(1)
        self.connect.assert_not_called()
        self.github.assert_not_called()

    def test_numeric_published_tags_and_constructed_link(self):
        self.response.read.return_value = json.dumps([
            release("v0.10.1", link("v0.10.1", updates.update_index("Windows" if os.name == "nt" else "Linux"))), release("v1.0.0", draft=True), release("v1.2.0", prerelease=True),
            release("v0.9.5"), release("v0.11\nbad"), release("2.0.0"), release("v2.0", upcoming_release=True),
            release("v3.0", _links={"self": "https://example.org/"}), release("v4.0", released_at="2025-01-01"),
            release("v5.0", released_at="2999-01-01T00:00:00Z"), release("v6.0", released_at=None), {}]).encode()
        self.response.read.side_effect = [self.response.read.return_value, pointer()]
        self.assertIn("update|v0.10.1|GitHub unavailable", self.run_check())
        self.connect.assert_called_with("gitlab.com", timeout=8)
        self.assertEqual(self.client.request.call_args_list[0].args, ("GET", API + "/releases?per_page=30"))
        self.assertEqual(self.client.close.call_count, 2)

    def test_current_and_no_published_releases(self):
        self.github.side_effect = None
        self.github.return_value = b"[]"
        name = updates.update_index("Windows" if os.name == "nt" else "Linux")
        self.response.read.return_value = json.dumps([release("v0.9", link("v0.9", name))]).encode()
        self.assertIn("up to date", self.run_check())
        self.response.read.return_value = b"[]"
        self.assertIn("No numbered", self.run_check())

    def test_install_offer_requires_pinned_platform_index_and_lfs_metadata(self):
        platform = "Windows" if os.name == "nt" else "Linux"
        name = updates.update_index(platform)
        index = link("v1.0.0", name)
        package = link("v1.0.0", "Crackdown-The-Agency-Edition-1.0.0-" +
                       ("Windows.zip" if platform == "Windows" else "Linux-experimental.tar.gz"))
        feed = json.dumps([release("v1.0.0", package, index)]).encode()
        self.response.read.side_effect = [feed, pointer()]
        self.assertIn("update|v1.0.0|GitHub unavailable", self.run_check())
        self.assertEqual(self.client.request.call_args.args,
                         ("GET", f"{API}/repository/files/v1.0.0%2F{name}/raw?ref={COMMIT}&lfs=false"))
        self.assertEqual(self.client.close.call_count, 2)
        for bad in (b"invalid", pointer(0), pointer(updates.LIMIT + 1), pointer(digest="z" * 64), pointer() + b"x"):
            self.response.read.side_effect = [feed, bad]
            self.assertIn("Check unavailable", self.run_check(1))

    def test_rejects_untrusted_or_mismatched_asset_before_pointer_request(self):
        name = updates.update_index("Windows" if os.name == "nt" else "Linux")
        index = link("v1.0.0", name)
        url = index["url"]
        for bad in (url.replace("gitlab.com", "example.org"), url.replace("linkssy4", "other"),
                    url.replace(COMMIT, "release-assets"), url.replace("v1.0.0", "v0.1"),
                    url.replace(name, "other.zip"), url + "&redirect=1", None):
            with self.subTest(url=bad):
                self.response.read.return_value = json.dumps([release("v1.0.0", index | dict(url=bad))]).encode()
                self.assertIn("Check unavailable", self.run_check(1))
        self.assertTrue(all(c.args[1] == API + "/releases?per_page=30" for c in self.client.request.call_args_list))

    def test_install_offer_for_exact_platform_archive(self):
        self.config.write_text('{"repo":"linkssy2/Crackdown-The-Agency-Edition","version":"0.1.3"}')
        stem = "Crackdown-The-Agency-Edition-0.1.4-"
        windows, linux = stem + "Windows.zip", stem + "Linux-experimental.tar.gz"
        name, other = (windows, linux) if os.name == "nt" else (linux, windows)
        package = link("v0.1.4", name)
        def check(*assets, metadata=pointer(2 << 30), expected=0):
            files = [link("v0.1.4", other), link("v0.1.4", stem + "Source.zip"), *assets]
            self.response.read.side_effect = [json.dumps([release("v0.1.4", *files)]).encode(), metadata]
            return self.run_check(expected)

        self.assertIn("update|v0.1.4|GitHub unavailable", check(package))
        self.assertNotIn("update|", check())
        self.assertIn("Check unavailable", check(package, package, expected=1))
        self.assertNotIn("update|", check(link("v0.1.4", name.replace("0.1.4", "0.1.3"))))
        for bad in (pointer(0), pointer(True), pointer((2 << 30) + 1), pointer(digest=""), pointer(digest="z" * 64)):
            with self.subTest(pointer=bad):
                self.assertIn("Check unavailable", check(package, metadata=bad, expected=1))

    def test_failed_http_does_not_follow_redirects_or_print_response(self):
        for status in (301, 403, 404, 429, 503):
            self.response.status = status
            self.run_check(1)
        self.response.read.assert_not_called()
        self.assertEqual(self.connect.call_count, 5)
        self.assertEqual(self.client.close.call_count, 5)

    def test_matching_hosts_and_conflicts(self):
        tag = "v1.0.1"
        suffix = "Windows.zip" if os.name == "nt" else "Linux-experimental.tar.gz"
        name = f"Crackdown-The-Agency-Edition-{tag[1:]}-{suffix}"
        item = dict(name=name, size=256, digest="sha256:" + "a"*64, state="uploaded",
                    browser_download_url=f"https://github.com/{updates.PROFILE}/releases/download/{tag}/{name}")
        hub = dict(tag_name=tag, assets=[item], draft=False, prerelease=False, published_at="2025-01-01T00:00:00Z",
                   html_url=f"https://github.com/{updates.PROFILE}/releases/tag/{tag}")
        lab = release(tag, link(tag, name))
        with patch.object(updates, "github", side_effect=lambda *_: json.dumps([hub]).encode()), \
                patch.object(updates, "gitlab", side_effect=lambda path, _: pointer() if "files/" in path else json.dumps([lab]).encode()):
            self.assertEqual(self.run_check(), "update|" + tag)
            for change in (dict(digest="sha256:" + "b"*64), dict(size=257)):
                with patch.dict(item, change):
                    self.assertIn("Conflicting", self.run_check(1))
            for number in ("0.9.1", "1.1.0"):
                newer = "v"+number
                with patch.dict(lab, release(newer, link(newer, name.replace("1.0.1", number)))):
                    self.assertEqual(self.run_check(), "update|" + max(tag, newer))
            with patch.object(updates, "gitlab", side_effect=TimeoutError):
                self.assertIn("update|" + tag + "|GitLab unavailable", self.run_check())
                with patch.dict(item, browser_download_url="https://example.org/file"):
                    self.run_check(1)
                with patch.dict(hub, prerelease=True):
                    self.assertNotIn("update|", self.run_check())
                with patch.object(updates, "github", side_effect=TimeoutError):
                    self.assertIn("Check unavailable", self.run_check(1))
            with patch.object(updates, "github", side_effect=TimeoutError):
                self.assertIn("update|" + tag + "|GitHub unavailable", self.run_check())

    def test_manual_appimage_verifies_link(self):
        tag = "v1.0.0"
        name = f"Crackdown-The-Agency-Edition-1.0.0-Linux-x86_64.AppImage"
        lab = release(tag, link(tag, name))
        self.response.read.side_effect = [json.dumps([lab]).encode(), pointer()]
        self.response.getheader.return_value = "256"
        with patch.dict(os.environ, CRACKDOWN_APPIMAGE="1"):
            result = updates.latest_release(updates.PROFILE, (0, 9, 0), "Linux")
            self.assertEqual(self.client.request.call_args.args[0], "HEAD")
            self.assertEqual(result["page"], lab["_links"]["self"])
            self.assertIsNone(updates.install_asset(result, "Linux"))

    def test_timeout_and_invalid_data(self):
        for body in (b"null", b"not json", b"{}", b" " * updates.LIMIT + b"[]"):
            self.response.read.return_value = body
            self.run_check(1)
        self.response.read.assert_called_with(updates.LIMIT + 1)
        self.client.getresponse.side_effect = TimeoutError()
        self.run_check(1)
        self.assertEqual(self.client.close.call_count, 5)


if __name__ == "__main__":
    unittest.main()
