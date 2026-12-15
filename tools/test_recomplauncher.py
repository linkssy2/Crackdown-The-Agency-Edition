"""Exercise the portable contract with a tiny synthetic disc and isolated data."""
import argparse
import hashlib
import json
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_disc_import import image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
import setup_backend as backend
import build_game
import disc_import
import game_files


class PortableTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="Agency install ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.assets = self.root / "assets"
        self.assets.mkdir()
        self.iso = self.assets / "Original disc.iso"
        self.iso.write_bytes(image())
        self.target = self.assets / ".installed"
        self.done = self.assets / backend.READY
        self.args = argparse.Namespace(game=None, tu=None, dlc1=None, dlc2=None)
        self.messages = []
        runtime = patch.object(backend, "prepare_runtime", return_value=({"module": "fixture"}, False))
        self.runtime = runtime.start()
        self.addCleanup(runtime.stop)
        manifest = self.root / "disc.json"
        expected = {key: [len(data), hashlib.sha256(data).hexdigest()]
                    for key, data in (("default.xex", b"XEX2"), ("Tracks/Title.dat", b"music"))}
        raw = (json.dumps(expected, sort_keys=True, indent=2) + "\n").encode()
        manifest.write_bytes(raw)
        digest = hashlib.sha256(raw).hexdigest()
        packs = [("Disc", "default.xex", *expected["default.xex"])]
        for file, key in zip(("title-update/TU6", "dlc-packages/free", "dlc-packages/four"),
                             ("tu", "dlc1", "dlc2")):
            data = key.encode()
            path = self.assets / ("raw " + key)
            path.write_bytes(data)
            packs.append((key, file, len(data), hashlib.sha256(data).hexdigest()))
        for module, attr, value in [(backend, "MANIFEST", manifest), (disc_import, "MANIFEST_SHA256", digest),
                                    (backend, "PACKS", packs), (game_files, "CONTENT", ["Tracks/Title.dat"])]:
            guard = patch.object(module, attr, value)
            guard.start()
            self.addCleanup(guard.stop)

    def prepare(self):
        backend.install(self.root, self.args, self.messages.append)

    def test_auto_prepare_and_repeat_without_inputs(self):
        self.prepare()
        self.assertTrue(self.done.is_file())
        self.assertEqual((self.target / "dlc-packages/four").read_bytes(), b"dlc2")
        self.assertEqual(self.iso.read_bytes(), image())
        self.iso.unlink()
        self.done.unlink()
        for file in self.assets.glob("raw *"):
            file.unlink()
        self.prepare()
        self.assertEqual(json.loads(self.done.read_text())["format"], 3)
        self.assertEqual(self.messages[-1], "progress 1.000 Game files ready")
        self.runtime.return_value = ({"module": "fixture"}, True)
        self.prepare()
        self.assertEqual(self.messages[-1], "progress 1.000 Already built")
        self.assertFalse(list(self.assets.glob(".setup-*")))

    def test_legacy_marker_permits_sibling_reuse_but_requires_new_build(self):
        self.prepare()
        package = self.root / "package"
        assets = package / "assets"
        assets.mkdir(parents=True)
        (assets / "SETUP.txt").touch()
        legacy = assets / ".crackdown-ready.json"
        legacy.write_bytes(b'{"format":2}')
        marker = assets / backend.READY
        self.runtime.side_effect = ValueError("Could not build")
        with self.assertRaisesRegex(ValueError, "Could not build"):
            backend.install(package, self.args, self.messages.append)
        self.assertFalse(marker.exists())
        self.runtime.side_effect = None
        backend.install(package, self.args, self.messages.append)
        self.assertEqual(self.runtime.call_args.args[1:3], (self.target, marker))
        self.assertEqual(json.loads(marker.read_text())["format"], 3)
        self.assertEqual(legacy.read_bytes(), b'{"format":2}')
        self.assertFalse((assets / ".installed").exists())

    def test_explicit_folder_and_packages(self):
        folder = self.root / "user disc"
        folder.mkdir()
        disc_import.import_disc(self.iso, backend.MANIFEST, folder)
        self.args.game = folder
        self.args.tu, self.args.dlc1, self.args.dlc2 = [self.assets / ("raw " + key)
                                                        for key in ("tu", "dlc1", "dlc2")]
        self.prepare()
        self.assertTrue(self.done.is_file())
        self.assertFalse((folder / "title-update").exists())

    def test_reject_wrong_input_even_when_ready(self):
        self.prepare()
        marker = self.done.read_bytes()
        for field, key in (("game", "game"), ("tu", "update"), ("dlc1", "dlc1"), ("dlc2", "dlc2")):
            with self.subTest(field=field):
                setattr(self.args, field, self.done)
                with self.assertRaisesRegex(backend.WrongInput, "wrong-input " + key) as error:
                    self.prepare()
                if key != "game":
                    self.assertIn("Select the supported raw", str(error.exception))
                    self.assertNotIn(str(self.done), str(error.exception))
                setattr(self.args, field, None)
                self.assertEqual(self.done.read_bytes(), marker)

    def test_corrupt_disc_leaves_no_install(self):
        damaged = bytearray(image())
        damaged[36 * 2048] ^= 1
        self.iso.write_bytes(damaged)
        with self.assertRaisesRegex(backend.WrongInput, "wrong-input game"):
            self.prepare()
        self.assertFalse(self.done.exists() or self.target.exists())
        self.assertFalse(list(self.assets.glob(".setup-*")))

    def test_flat_reuse_never_copies_disc(self):
        self.prepare()
        for file in self.target.iterdir():
            file.rename(self.assets / file.name)
        self.target.rmdir()
        self.prepare()
        self.assertFalse(self.target.exists())
        self.assertEqual(game_files.asset_directory(self.assets), self.assets)

    def test_existing_directory_protected(self):
        self.target.mkdir()
        valuable = self.target / "my data"
        valuable.write_bytes(b"mine")
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            self.prepare()
        self.assertEqual(valuable.read_bytes(), b"mine")
        self.assertFalse(self.done.exists())

    def test_failed_runtime_can_retry(self):
        self.runtime.side_effect = ValueError("Could not build")
        with self.assertRaisesRegex(ValueError, "Could not build"):
            self.prepare()
        self.assertFalse(self.done.exists())
        self.assertTrue(self.target.is_dir())
        self.runtime.side_effect = None
        self.prepare()
        self.assertEqual(json.loads(self.done.read_text())["build"]["module"], "fixture")

    def test_already_running(self):
        with backend.exclusive(self.root):
            child = subprocess.run([sys.executable, "-B", backend.__file__, "--root", str(self.root),
                                    "launch", "--dry-run"], capture_output=True, text=True, timeout=20)
        self.assertNotEqual(0, child.returncode)
        self.assertIn("already running", child.stderr)

    def test_managed_windows_command_and_exit(self):
        self.prepare()
        game = self.root / "game"
        game.mkdir()
        for name in ("Crackdown.exe", "Crackdown.update.dll", "dxcompiler.dll", "dxil.dll",
                     "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll"):
            (game / name).write_bytes(b"fixture")
        with patch.object(backend, "WINDOWS", True), patch.dict(os.environ, {"XEX_HITCH_TRACE": "1"}), \
                patch.object(backend.subprocess, "call", return_value=47) as spawn:
            legacy = self.assets / ".crackdown-ready.json"
            self.done.rename(legacy)
            for dry_run in (False, True):
                with self.assertRaisesRegex(ValueError, "Prepare files"):
                    backend.launch(self.root, dry_run, ())
            spawn.assert_not_called()
            legacy.rename(self.done)
            self.assertEqual(backend.launch(self.root, False, ()), 47)
            spawn.assert_called_once()
            self.assertEqual(spawn.call_args.args[0], [str(game / "Crackdown.exe"), "--instance", "7"])
            self.assertEqual(spawn.call_args.kwargs["cwd"], game)
            env = spawn.call_args.kwargs["env"]
            self.assertEqual(env["XEX_LANE_VERTEX_REUSE"], "0")
            self.assertNotIn("XEX_HITCH_TRACE", env)
            self.assertEqual(env["XEX_DIAGNOSTICS"], "0")


class Contracts(unittest.TestCase):
    def test_guest_cache_requires_current_vmx(self):
        with tempfile.TemporaryDirectory() as temp:
            game = Path(temp).resolve()
            vmx = game / "compiler/include/cpu/ppc_vmx.h"
            vmx.parent.mkdir(parents=True)
            vmx.write_bytes(b"original")
            host, module = game / build_game.HOST, game / build_game.MODULE
            host.write_bytes(b"host")
            module.write_bytes(b"compiled")
            os.utime(host, (1, 1))
            cached = {"host": build_game.digest(host), "module": build_game.digest(module),
                      "recipe": build_game.digest(Path(build_game.__file__)), "vmx": build_game.digest(vmx)}
            with patch.object(build_game.subprocess, "run", side_effect=OSError("compiler unavailable")) as run:
                self.assertIs(build_game.build_guest(game, game, str, cached), cached)
                run.assert_not_called()
                vmx.write_bytes(b"corrected")
                with self.assertRaisesRegex(OSError, "compiler unavailable"):
                    build_game.build_guest(game, game, str, cached)
                run.assert_called_once()
                self.assertEqual(module.read_bytes(), b"compiled")

    def test_manifests(self):
        for directory in (ROOT, ROOT / "linux"):
            data = json.loads((directory / "recomplauncher.json").read_text())
            args = data["prepare"]["args"]
            self.assertEqual([p["sha256"] for p in data["inputs"][1:]], [p[3] for p in backend.PACKS[1:]])
            self.assertEqual(args[-4:], ["--game={input:game}", "--tu={input:update}",
                                         "--dlc1={input:dlc1}", "--dlc2={input:dlc2}"])
            self.assertTrue(data["prepare"]["keeps_copy"])
            self.assertEqual(data["prepare"]["done"], ["{install}/assets/" + backend.READY])
            self.assertEqual(data["start"]["args"][-1], "launch")
            self.assertTrue(all("/hdd7/" in path or path.endswith("/settings.toml") for path in data["saves"]))
            self.assertEqual(4, len(data["saves"]))


if __name__ == "__main__":
    unittest.main()
