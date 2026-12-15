"""Offline Linux checks. No game, backend, account or graphics device."""
import hashlib
import os
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import launcher


class LaunchTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="Agency test ")
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve()
        self.root = self.base / "package"
        self.root.mkdir()
        self.native = self.root / "Crackdown"
        self.native.write_bytes(b"fixture")
        self.native.chmod(0o700)
        (self.root / "lib").mkdir()
        for file in (*launcher.GUESTS, *launcher.LIBRARIES):
            (self.root / file).write_bytes(b"fixture")
        (self.root / "assets").mkdir()
        self.ready = self.root / "assets/.crackdown-ready-v3.json"
        self.ready.write_text("{}")
        (self.root / "assets/SETUP.txt").write_text("fixture")
        self.opts = launcher.argparse.Namespace(instance=7, diagnostic=False)
        self.assets = self.base / "assets"
        for name in (*launcher.CONTENT, "default.xex"):
            path = self.assets / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")
        cases = (("test disc", "default.xex", 7, hashlib.sha256(b"fixture").hexdigest()),)
        guard = patch.object(launcher, "PACKS", cases)
        guard.start()
        self.addCleanup(guard.stop)

    def test_parent_assets_and_first_run(self):
        paths = list(self.root.iterdir())
        with patch.dict(os.environ, {"XEX_DIAGNOSTICS": "1", "XEX_PAD_SCRIPT": "1", "REXLIVELESS_MOCK": "1", "SDL_AUDIO_DRIVER": "dummy"}):
            directory, command, env = launcher.prepare(self.root, self.opts)
        self.assertEqual(directory, self.root)
        self.assertEqual(command, [str(self.native), "--instance", "7"])
        self.assertEqual(env["XEX_LANE_VERTEX_REUSE"], "0")
        self.assertEqual(env["XEX_DIAGNOSTICS"], "0")
        self.assertFalse({"XEX_PAD_SCRIPT", "REXLIVELESS_MOCK", "SDL_AUDIO_DRIVER", "XEX_HITCH_TRACE"} & env.keys())
        self.assertEqual(paths, list(self.root.iterdir()))

    def test_mismatched_hash(self):
        (self.assets / "default.xex").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            launcher.prepare(self.root, self.opts)

    def test_missing_data(self):
        (self.assets / "crowd/crowdConcat.ccf").unlink()
        with self.assertRaisesRegex(ValueError, "crowd"):
            launcher.prepare(self.root, self.opts)

    def test_portable_requires_setup_and_only_the_update_module(self):
        (self.root / "Crackdown.so").unlink()
        launcher.prepare(self.root, self.opts)
        self.ready.rename(self.root / "assets/.crackdown-ready.json")
        with self.assertRaisesRegex(ValueError, "Prepare from assets"):
            launcher.prepare(self.root, self.opts)

    def test_missing_native_update(self):
        (self.root / "Crackdown.update.so").unlink()
        with self.assertRaisesRegex(ValueError, "Crackdown.update.so"):
            launcher.prepare(self.root, self.opts)

    def test_profile_isolation(self):
        (self.root / "hdd7").symlink_to(self.base)
        with self.assertRaisesRegex(ValueError, "redirected"):
            launcher.prepare(self.root, self.opts)

    def test_no_redirected_runtime(self):
        redirected = self.base / "other"
        (redirected / "out/build").mkdir(parents=True)
        (redirected / "out/build/linux-native").symlink_to(self.root)
        with self.assertRaisesRegex(ValueError, "dedicated"):
            launcher.prepare(redirected, self.opts)

    def test_missing_library(self):
        for name in launcher.LIBRARIES:
            with self.subTest(name=name):
                file = self.root / name
                content = file.read_bytes()
                file.unlink()
                with self.assertRaisesRegex(ValueError, file.name):
                    launcher.prepare(self.root, self.opts)
                file.write_bytes(content)

    def test_diagnostic_session(self):
        self.opts.instance = 2
        self.opts.diagnostic = True
        _, command, env = launcher.prepare(self.root, self.opts)
        self.assertEqual(command, [str(self.native), "--instance", "2"])
        self.assertEqual(env["XEX_HITCH_TRACE"], "1")
        self.assertEqual(env["XEX_DIAGNOSTICS"], "1")

    def test_no_duplicate_play(self):
        def busy(*args, **kwargs):
            with self.assertRaisesRegex(ValueError, "already running"):
                launcher.launch(self.root, self.opts)
            return 0
        with patch.object(launcher, "ensure_menus") as menus, patch.object(launcher.subprocess, "call", side_effect=busy) as child:
            self.assertEqual(launcher.launch(self.root, self.opts), 0)
            self.assertEqual(child.call_count, 1)
            menus.assert_called_once_with(self.root, self.root, repair=True)

    def test_menu_checks_are_read_only_and_repair_precedes_play(self):
        with patch.dict(sys.modules, {"overlays": None}), self.assertRaisesRegex(ValueError, "payload folder"):
            launcher.ensure_menus(self.root, self.root, repair=True)
        overlays = Mock()
        overlays.overlays_ready.return_value = False
        with patch.dict(sys.modules, {"overlays": overlays}), patch.object(launcher.subprocess, "call") as child:
            with self.assertRaisesRegex(ValueError, "Prepare from assets"):
                launcher.ensure_menus(self.root, self.root, repair=False)
            overlays.prepare_overlays.assert_not_called()
            overlays.prepare_overlays.side_effect = ValueError("bad menu")
            with self.assertRaisesRegex(ValueError, "bad menu"):
                launcher.launch(self.root, self.opts)
            overlays.prepare_overlays.assert_called_once_with(self.assets, self.root)
            child.assert_not_called()
            overlays.prepare_overlays.side_effect = None
            launcher.launch(self.root, self.opts)
            child.assert_called_once()


if __name__ == "__main__":
    unittest.main()
