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


class ReleaseChecks(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.config = Path(folder.name) / "release.json"
        self.config.write_text('{"repo":"team/agency","version":"0.9.0"}')
        for guard in (patch.object(updates, "RELEASE", self.config),
                      patch.dict(os.environ, RECOMPLAUNCHER="0")):
            guard.start()
            self.addCleanup(guard.stop)
        guard = patch.object(updates, "HTTPSConnection")
        self.connect = guard.start()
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
        with patch.dict(os.environ, CRACKDOWN_APPIMAGE="1"):
            self.assertIn("AppImage", self.run_check())
        self.config.unlink()
        self.assertIn("first GitHub release", self.run_check())
        self.connect.assert_not_called()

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
                profile = dict(format=1, repo="team/agency", prepare=dict(program=program), start=dict(program=program))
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
                manifest.write_text('{"repo":"another/project"}')
                with self.assertRaises(ValueError):
                    packaging.package_stream(name, manifest)
                release.write_text('{"repo":"team/agency","version":"0.9","token":"unexpected"}')
                with self.assertRaises(ValueError):
                    list(packaging.payload(windows))
                release.unlink()

    def test_bad_identity_stays_offline(self):
        for repo, version in [("owner/..", "1.0"), ("team/agency?token=x", "0.1.0"),
                              ("team/agency", "v0.9.0-rc1"), ("team/other/path", "0.1")]:
            self.config.write_text(json.dumps(dict(repo=repo, version=version)))
            self.run_check(1)
        self.connect.assert_not_called()

    def test_numeric_published_tags_and_constructed_link(self):
        self.response.read.return_value = json.dumps([
            dict(tag_name=tag, draft=draft, prerelease=tag=="1.2.0", published_at="2026-01-02", html_url="https://example.org/")
            for tag, draft in [("v0.10.1", False), ("1.0.0", True), ("1.2.0", False), ("v0.9.5", False),
                               ("v0.11\nbad", False), ("0.10.0", False)]]).encode()
        self.assertEqual(self.run_check(), "Version 0.10.1 is available. https://github.com/team/agency/releases/tag/v0.10.1")
        self.connect.assert_called_once_with("api.github.com", timeout=8)
        self.client.request.assert_called_once_with("GET", "/repos/team/agency/releases?per_page=100",
                                                    headers={"Accept": "application/vnd.github+json", "User-Agent": "AgencyEdition"})
        self.client.close.assert_called_once()

    def test_current_and_no_published_releases(self):
        self.response.read.return_value = b'[{"tag_name":"v0.9","draft":false,"published_at":"2026-05-01"}]'
        self.assertIn("up to date", self.run_check())
        self.response.read.return_value = b"[]"
        self.assertIn("No numbered", self.run_check())

    def test_install_offer_requires_uploaded_platform_index_with_digest(self):
        platform = "Windows" if os.name == "nt" else "Linux"
        asset = dict(name=updates.update_index(platform), state="uploaded", size=256, digest="sha256:" + "b" * 64)
        for changes in ({}, {"state": "starter"}, {"name": "game.zip"}, {"digest": None}):
            self.response.read.return_value = json.dumps([dict(
                tag_name="v1.0.0", draft=False, published_at="2026-01-02", assets=[asset | changes])]).encode()
            result = self.run_check()
            if changes:
                self.assertIn("https://github.com/team/agency/", result)
            else:
                self.assertEqual(result, "update|v1.0.0")

    def test_install_offer_for_exact_platform_archive(self):
        self.config.write_text('{"repo":"linkssy2/Crackdown-The-Agency-Edition","version":"0.1.3"}')
        stem = "Crackdown-The-Agency-Edition-0.1.4-"
        windows, linux = stem + "Windows.zip", stem + "Linux-experimental.tar.gz"
        name, other = (windows, linux) if os.name == "nt" else (linux, windows)
        package = dict(name=name, state="uploaded", size=2 << 30, digest="sha256:" + "a" * 64)
        def check(*assets):
            files = [package | dict(name=other), package | dict(name=stem + "Source.zip"), *assets]
            self.response.read.return_value = json.dumps([dict(
                tag_name="v0.1.4", draft=False, published_at="2026-01-02", assets=files)]).encode()
            return self.run_check()

        self.assertEqual(check(package), "update|v0.1.4")
        self.assertIn("/releases/tag/v0.1.4", check())
        self.assertIn("/releases/tag/v0.1.4", check(package, package))
        for change in (dict(name=name.replace("0.1.4", "0.1.3")), dict(state="starter"),
                       dict(size=0), dict(size=True), dict(size=(2 << 30) + 1),
                       dict(digest=None), dict(digest="sha256:" + "z" * 64)):
            with self.subTest(change=change):
                self.assertIn("/releases/tag/v0.1.4", check(package | change))

    def test_failed_http_does_not_follow_redirects_or_print_response(self):
        for status in (301, 403, 404, 429, 503):
            self.response.status = status
            self.run_check(1)
        self.response.read.assert_not_called()
        self.assertEqual(self.connect.call_count, 5)
        self.assertEqual(self.client.close.call_count, 5)

    def test_timeout_and_invalid_data(self):
        for body in (b"null", b"not json", b"[{}]", b" " * updates.LIMIT + b"[]"):
            self.response.read.return_value = body
            self.run_check(1)
        self.response.read.assert_called_with(updates.LIMIT + 1)
        self.client.getresponse.side_effect = TimeoutError()
        self.run_check(1)
        self.assertEqual(self.client.close.call_count, 5)


if __name__ == "__main__":
    unittest.main()
