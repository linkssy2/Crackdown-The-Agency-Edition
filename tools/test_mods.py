"""Exercise the Mods helper offline with a synthetic release and small local files."""
from contextlib import ExitStack
import errno
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "launcher"))
import mods


def archive(extra=None):
    data = BytesIO()
    with zipfile.ZipFile(data, "w") as out:
        out.writestr("changes.bin", b"\x01")
        out.writestr("recipe.json", b"{}")
        if extra:
            out.writestr(extra, b"unexpected")
    return data.getvalue()


def response(data=b"", status=200, redirect=""):
    stream = BytesIO(data)
    stream.status = status
    stream.length = len(data)
    stream.getheader = lambda *args: redirect
    return stream


class Mods(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.folder = self.root / "mods/judge-dredd"
        self.flag = self.folder / "enabled"
        self.config = self.root / "release.json"
        self.version("0.1.3")
        self.zip = archive()
        self.results = {name: name.encode() for name in mods.FILES}
        pins = {k: (len(v), hashlib.sha256(v).hexdigest()) for k, v in self.results.items()}
        stack = ExitStack()
        self.addCleanup(stack.close)
        stack.enter_context(patch.multiple(mods, FILES=pins, RELEASE=self.config, ZIP_SHA256=hashlib.sha256(self.zip).hexdigest()))
        self.ready = stack.enter_context(patch.object(mods, "prepared_build", return_value=True))
        self.assets = stack.enter_context(patch.object(mods, "verify_assets"))
        self.pack = stack.enter_context(patch.object(mods, "verify_file"))
        self.build = stack.enter_context(patch.object(mods, "rebuild", return_value=self.results))
        self.connect = stack.enter_context(patch.object(mods, "HTTPSConnection"))
        self.client = self.connect.return_value
        self.client.getresponse.return_value = response(self.zip)

    def version(self, version):
        self.config.write_text(json.dumps(dict(repo="linkssy2/Crackdown-The-Agency-Edition", version=version)))

    def run_action(self, action):
        return mods.manage(self.root, action, lambda *_: None).split("|")[0]

    def test_install_toggle_and_repair(self):
        self.assertEqual(self.run_action("status"), "available")
        self.connect.assert_not_called()
        self.assertEqual(self.run_action("install"), "enabled")
        self.assertEqual(self.flag.read_bytes(), mods.FLAG)
        self.assertEqual(self.run_action("disable"), "disabled")
        self.assertFalse(self.flag.exists())
        self.assertEqual(self.run_action("enable"), "enabled")
        self.assertEqual(self.run_action("status"), "enabled")
        self.connect.assert_called_once()
        path = self.folder / "roster/Agents.txt"
        path.write_bytes(b"X" * path.stat().st_size)
        self.assertEqual(self.run_action("status"), "repair")
        self.client.getresponse.return_value = response(self.zip)
        self.assertEqual(self.run_action("install"), "enabled")
        self.assertEqual(path.read_bytes(), self.results["roster/Agents.txt"])

    def test_unpublished_and_missing_game(self):
        self.ready.return_value = False
        self.assertEqual(self.run_action("install"), "unavailable")
        self.ready.return_value = True
        self.version("0.1.2")
        self.assertEqual(self.run_action("install"), "unavailable")
        self.config.unlink()
        self.assertEqual(self.run_action("status"), "unavailable")
        self.connect.assert_not_called()
        self.assertFalse(self.folder.exists())

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux launcher lock and filesystem")
    def test_native_lock_and_no_replace(self):
        with mods.exclusive(self.root), self.assertRaisesRegex(ValueError, "already running"):
            mods.perform(self.root, "install", lambda *_: None)
        self.connect.assert_not_called()
        unsupported = OSError(errno.EOPNOTSUPP, "no atomic rename")
        with patch.object(mods.xdvdfs, "publish_noreplace", side_effect=unsupported):
            self.assertEqual(self.run_action("install"), "enabled")
            self.assertEqual(self.flag.stat().st_nlink, 1)
            self.assertEqual(self.run_action("disable"), "disabled")
            self.assets.side_effect = lambda *_: self.flag.write_bytes(b"foreign")
            with self.assertRaises(FileExistsError):
                self.run_action("enable")
            self.assertEqual(self.flag.read_bytes(), b"foreign")

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux symlinks")
    def test_redirected_marker_and_data(self):
        self.assertEqual(self.run_action("install"), "enabled")
        target = self.root / "outside"
        target.write_bytes(mods.FLAG)
        self.flag.unlink()
        self.flag.symlink_to(target)
        with self.assertRaises(ValueError):
            self.run_action("disable")
        self.assertEqual(target.read_bytes(), mods.FLAG)
        self.flag.unlink()
        overlay = self.folder / "base/global.dff"
        overlay.unlink()
        overlay.symlink_to(target)
        with self.assertRaises(ValueError):
            self.run_action("enable")
        self.assertFalse(self.flag.exists())

    def test_pinned_release_path_and_no_redirect(self):
        self.version("v0.1.5")
        self.assertEqual(self.run_action("install"), "enabled")
        self.connect.assert_called_once_with("gitlab.com", timeout=12)
        self.client.request.assert_called_once()
        self.assertEqual(self.client.request.call_args.args, (
            "GET", "/linkssy4/crackdown-the-agency-edition/-/raw/release-assets/"
                   "v0.1.9/Crackdown-Judge-Dredd.zip?inline=false"))
        self.client.close.assert_called_once()

    def test_bad_download_never_installs(self):
        short = response(b"short")
        short.length = 30
        large = response()
        large.length = mods.LIMIT + 1
        for reply in (response(b"bad"), response(status=404), short, large,
                      response(status=302, redirect="https://gitlab.com/download"),
                      response(status=302, redirect="https://gitlab.com.example.org/")):
            self.connect.reset_mock()
            self.client.getresponse.return_value = reply
            with self.assertRaises(ValueError):
                self.run_action("install")
            self.assertFalse(self.folder.exists())
            self.connect.assert_called_once_with("gitlab.com", timeout=12)
            self.client.close.assert_called_once()
        self.build.assert_not_called()

    def test_unexpected_member_rejected_even_with_matching_digest(self):
        blob = archive("../game/file")
        with patch.object(mods, "ZIP_SHA256", hashlib.sha256(blob).hexdigest()), self.assertRaises(ValueError):
            mods.unpack(blob)

    def test_rebuild_failure_and_retry(self):
        self.build.return_value = {name: b"wrong" for name in self.results}
        with self.assertRaises(ValueError):
            self.run_action("install")
        self.assertFalse(self.folder.exists())
        self.build.return_value = self.results
        self.client.getresponse.return_value = response(self.zip)
        replace = os.replace
        def interrupt(src, dest):
            if dest.name == "Scene.xzp":
                raise OSError("out of disk space")
            return replace(src, dest)
        with patch.object(os, "replace", interrupt), self.assertRaises(OSError):
            self.run_action("install")
        self.assertFalse(self.flag.exists())
        self.assertEqual(self.run_action("status"), "repair")
        self.client.getresponse.return_value = response(self.zip)
        self.assertEqual(self.run_action("install"), "enabled")

    def test_preserve_foreign_files(self):
        self.folder.mkdir(parents=True)
        foreign = self.folder / "note.txt"
        foreign.write_text("keep this")
        with self.assertRaises(ValueError):
            self.run_action("install")
        self.connect.assert_not_called()
        self.assertEqual(foreign.read_text(), "keep this")

    def test_invalid_game_stops_before_connect(self):
        self.assets.side_effect = ValueError("wrong pack")
        self.assertEqual(self.run_action("status"), "unavailable")
        self.assets.assert_called_with(self.root / "assets")
        with self.assertRaisesRegex(ValueError, "wrong pack"):
            self.run_action("install")
        self.connect.assert_not_called()

    def test_either_pack_supplies_agent(self):
        free, four = mods.PACKS[2:]
        for available in ((free,), (four,), (free, four)):
            with self.subTest(available=[p[0] for p in available]):
                def verify(path, pack):
                    self.assertEqual(path, self.root / "assets" / pack[1])
                    if pack not in available:
                        raise ValueError("missing or damaged")
                self.pack.side_effect = verify
                self.assertEqual(mods.agent_pack(self.root / "assets"), self.root / "assets" / available[0][1])

    def test_no_verified_agent_blocks_download(self):
        self.pack.side_effect = ValueError("missing or damaged")
        self.assertEqual(self.run_action("status"), "unavailable")
        with self.assertRaisesRegex(ValueError, "Free-For-All or Four-Play"):
            self.run_action("install")
        self.connect.assert_not_called()
        self.assertFalse(self.folder.exists())

    def test_four_play_rebuild_and_missing_pack_after_install(self):
        self.pack.side_effect = [OSError("Free-For-All missing"), None]
        self.assertEqual(self.run_action("install"), "enabled")
        self.assertEqual(self.build.call_args.args[-1], self.root / "assets" / mods.PACKS[3][1])
        self.pack.side_effect = ValueError("removed")
        self.assertIn("Inactive", mods.manage(self.root, "status", lambda *_: None))
        self.assertEqual(self.run_action("disable"), "unavailable")
        self.assertFalse(self.flag.exists())
        with self.assertRaisesRegex(ValueError, "Free-For-All or Four-Play"):
            self.run_action("enable")
        self.connect.assert_called_once()

    def test_delta_bounds(self):
        from dredd import _assemble
        self.assertEqual(_assemble([["xor", "a", 0, 2, 0], ["zero", 1]], {"a": b"ab"}, b"\x01\x02", 3), b"\x60\x60\0")
        for op in (["copy", "a", -1, 1], ["add", 0, 5], ["zero", 4], ["read", 0, 1]):
            with self.assertRaises(ValueError):
                _assemble([op], {"a": b"abc"}, b"b", 3)


if __name__ == "__main__":
    unittest.main()
