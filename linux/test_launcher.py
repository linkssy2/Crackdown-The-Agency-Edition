"""Offline Linux checks. No game, backend, account or graphics device."""
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import launcher


class LaunchTests(unittest.TestCase):
    def setUp(self):
        env = patch.dict(os.environ, RECOMPLAUNCHER="", RECOMPLAUNCHER_DATA="", CRACKDOWN_DATA="", CRACKDOWN_APPIMAGE="")
        env.start()
        self.addCleanup(env.stop)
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
        cases = tuple((name, path, 7, hashlib.sha256(b"fixture").hexdigest()) for name, path, *_ in launcher.PACKS)
        for name in (*launcher.CONTENT, cases[0][1], cases[1][1]):
            path = self.assets / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")
        guard = patch.object(launcher, "PACKS", cases)
        guard.start()
        self.addCleanup(guard.stop)

    def managed_copy(self):
        data = self.base / "Managed data 雪"
        shutil.copytree(self.assets, data / "assets/.installed")
        shutil.copy2(self.ready, data / self.ready.relative_to(self.root))
        shutil.copy2(self.root / "Crackdown.update.so", data)
        (data / "settings.toml").write_text("skip_intro = false\n")
        (data / "linux-launcher.json").write_text(json.dumps(dict(renderer="d3d12", skip_intro=False)))
        return data

    def test_managed_command_uses_data_and_waits_for_child(self):
        import setup_backend
        data = self.managed_copy()
        other = self.base / "AppImage data"
        (self.root / "Crackdown.update.so").unlink()
        self.ready.unlink()
        (self.root / "linux-launcher.json").write_text(json.dumps(dict(skip_intro=True)))
        overlays = Mock()
        def run(command, *, cwd, env, pass_fds):
            self.assertEqual(command, [str(self.native), "--instance", "7"])
            self.assertEqual(cwd, data)
            self.assertEqual(env["RECOMPLAUNCHER_DATA"], str(data))
            self.assertEqual(env["XEX_SKIP_INTRO"], "0")
            self.assertEqual(env["RECOMPLAUNCHER_MODE"], "bigpicture")
            self.assertEqual(env["RECOMPLAUNCHER_PAD"], "xbox")
            self.assertTrue(Path(f"/proc/self/fd/{pass_fds[0]}").samefile(data / ".launcher.lock"))
            with self.assertRaisesRegex(ValueError, "already running"):
                launcher.launch(self.root, self.opts)
            return 23
        with patch.dict(os.environ, RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(data),
                        RECOMPLAUNCHER_MODE="bigpicture", RECOMPLAUNCHER_PAD="xbox", CRACKDOWN_DATA=str(other)), \
                patch.dict(sys.modules, {"overlays": overlays}), patch.object(launcher, "ROOT", self.root), \
                patch.object(setup_backend, "prepared_build", return_value=True) as ready, \
                patch.object(sys, "argv", ["launcher", "--play"]), patch.object(subprocess, "call", side_effect=run):
            self.assertFalse(launcher.native_skip_intro(self.root))
            self.assertEqual(launcher.main(), 23)
            ready.assert_called_once_with(self.root)
            overlays.prepare_overlays.assert_called_once_with(data / "assets/.installed", data)
            with setup_backend.exclusive(self.root) as fds:
                self.assertEqual(setup_backend.launch(self.root, False, fds), 23)
            self.assertFalse((self.root / ".launcher.lock").exists() or other.exists())

    def test_managed_requires_current_receipt_and_own_assets(self):
        import setup_backend
        data = self.managed_copy()
        with patch.dict(os.environ, RECOMPLAUNCHER_DATA=str(data)), \
                patch.object(setup_backend, "prepared_build", return_value=False) as check, \
                patch.object(subprocess, "call") as child:
            with self.assertRaisesRegex(ValueError, "Prepare from assets"):
                launcher.launch(self.root, self.opts)
            check.assert_called_once_with(self.root)
            check.return_value = True
            (data / "assets/.installed").rename(data / "offline")
            with self.assertRaisesRegex(ValueError, "Prepare from assets"):
                launcher.prepare(self.root, self.opts)
            (data / "assets/.installed").symlink_to(self.assets)
            with self.assertRaisesRegex(ValueError, "Prepare from assets"):
                launcher.prepare(self.root, self.opts)
            (data / "Crackdown.update.so").unlink()
            with self.assertRaisesRegex(ValueError, "Crackdown.update.so"):
                launcher.prepare(self.root, self.opts)
            child.assert_not_called()

    def test_native_check_requires_tu6_only_and_ignores_optional_packs(self):
        import setup_backend
        data = self.managed_copy()
        assets = data / "assets/.installed"
        paths = [assets / pack[1] for pack in launcher.PACKS]
        with patch.dict(os.environ, RECOMPLAUNCHER_DATA=str(data)), \
                patch.object(setup_backend, "prepared_build", return_value=True), \
                patch.object(launcher, "ROOT", self.root), patch.object(launcher, "ensure_menus"), \
                patch.object(sys, "argv", ["launcher", "--check"]), patch.object(sys, "stdout", io.StringIO()) as output:
            for installed in ((), (2,), (3,), (2, 3)):
                with self.subTest(installed=installed):
                    for i in (2, 3):
                        if i in installed:
                            paths[i].parent.mkdir(parents=True, exist_ok=True)
                            paths[i].write_bytes(b"fixture")
                        else:
                            paths[i].unlink(missing_ok=True)
                    self.assertEqual(launcher.main(), 0)
            paths[2].write_bytes(b"damaged")
            self.assertEqual(launcher.main(), 0)
            self.assertNotIn("DLC", output.getvalue())
            paths[1].unlink()
            with self.assertRaisesRegex(ValueError, "Title Update 6"):
                launcher.main()

    def test_managed_and_appimage_no_arguments_open_ui(self):
        for variable, flag in (("RECOMPLAUNCHER_DATA", "RECOMPLAUNCHER"), ("CRACKDOWN_DATA", "CRACKDOWN_APPIMAGE")):
            data = self.base / (variable + " first run")
            frontend = Mock()
            frontend.show.return_value = 0
            with self.subTest(launch=flag), patch.dict(os.environ, {variable:str(data), flag:"1"}), \
                    patch.dict(sys.modules, {"frontend":frontend}), patch.object(launcher, "ROOT", self.root), \
                    patch.object(sys, "argv", ["launcher"]), patch.object(subprocess, "call") as child:
                self.assertEqual(launcher.main(), 0)
                self.assertEqual(frontend.show.call_args.args[2], data / "linux-launcher.json")
                self.assertEqual(frontend.show.call_args.args[1].renderer, "vulkan")
                self.opts.renderer = "d3d12"
                with self.assertRaisesRegex(ValueError, "native Vulkan"):
                    launcher.prepare(self.root, self.opts)
                child.assert_not_called()
                self.assertFalse(data.exists())

    def test_packaged_entrypoints_preserve_arguments_and_status(self):
        scripts = Path(__file__).resolve().parent
        entry = self.root / "linux/recomplauncher.sh"
        entry.parent.mkdir()
        (self.root / "payload").mkdir()
        shutil.copyfile(scripts / entry.name, entry)
        entry.chmod(0o700)
        standalone = self.root / "Crackdown.sh"
        shutil.copyfile(scripts / standalone.name, standalone)
        fixture = ("import json, os, sys\nassert sys.flags.isolated and sys.dont_write_bytecode\n"
                   "print(json.dumps([sys.argv, os.getenv('RECOMPLAUNCHER')]))\nsys.exit(27)\n")
        ui = entry.with_name("launcher.py")
        backend = self.root / "payload/setup_backend.py"
        for target in (ui, backend):
            target.write_text(fixture)
        inputs = [f"--{name}=/test folder 雪/{name}" for name in ("game", "tu", "dlc1", "dlc2")]
        for script, args in ((entry, []), (entry, ["prepare", *inputs[:2]]), (entry, ["prepare", *inputs[:3]]),
                             (entry, ["prepare", *inputs[:2], inputs[3]]), (entry, ["prepare", *inputs]), (entry, ["prepare"]),
                             (entry, ["launch"]), (standalone, ["launch"]), (standalone, [])):
            with self.subTest(entry=script.name, action=args[:1]):
                result = subprocess.run(["/bin/sh", script, *args], cwd=self.base, text=True,
                                        capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 27, result.stderr)
                argv, managed = json.loads(result.stdout)
                self.assertEqual(managed, "1" if script == entry or args else "")
                expected = [str(backend), f"--root={self.root}", "--recomplauncher", *args] if args else [str(ui)]
                self.assertEqual(argv, expected)
        self.assertEqual(subprocess.run(["/bin/sh", entry, "update"], cwd=self.base, timeout=10,
                                        capture_output=True).returncode, 2)

    def test_incremental_update_blocks_stale_game_build(self):
        (self.root / "support").mkdir()
        (self.root / "support/.prepare-required").touch()
        with self.assertRaisesRegex(ValueError, "Prepare from assets"):
            launcher.prepare(self.root, self.opts)

    def test_native_mod_dispatch(self):
        import mods
        with patch.object(mods, "perform", return_value="enabled|ready") as action:
            report = Mock()
            self.assertTrue(launcher.manage_mod(self.root, self.opts, "status", report).startswith("unavailable|"))
            (self.root / "payload").mkdir()
            (self.root / "payload/mods.py").touch()
            for renderer in ("d3d12", "d3d11"):
                self.opts.renderer = renderer
                self.assertIn("Proton", launcher.manage_mod(self.root, self.opts, "install", report))
            action.assert_not_called()
            self.opts.renderer = "vulkan"
            self.assertEqual(launcher.manage_mod(self.root, self.opts, "install", report), "enabled|ready")
            action.assert_called_once_with(self.root, "install", report)

    def test_parent_assets_and_first_run(self):
        paths = list(self.root.iterdir())
        with patch.dict(os.environ, {"XEX_DIAGNOSTICS": "1", "XEX_HITCH_TRACE": "1", "XEX_PAD_SCRIPT": "1",
                                     "REXLIVELESS_MOCK": "1", "SDL_AUDIO_DRIVER": "dummy"}):
            directory, command, env = launcher.prepare(self.root, self.opts)
        self.assertEqual(directory, self.root)
        self.assertEqual(command, [str(self.native), "--instance", "7"])
        self.assertEqual(env["XEX_LANE_VERTEX_REUSE"], "0")
        self.assertEqual(env["XEX_DIAGNOSTICS"], "0")
        self.assertFalse({"XEX_PAD_SCRIPT", "REXLIVELESS_MOCK", "SDL_AUDIO_DRIVER", "XEX_HITCH_TRACE"} & env.keys())
        self.assertEqual(paths, list(self.root.iterdir()))

    def test_skip_intro_saved_preference_and_host_default(self):
        config = self.root / "settings.toml"
        prefs = self.root / "linux-launcher.json"
        self.assertTrue(launcher.native_skip_intro(self.root))
        config.write_text("skip_intro = false # show logos\n[controls]\n")
        self.assertFalse(launcher.native_skip_intro(self.root))
        with patch.dict(os.environ, {"XEX_SKIP_INTRO": "1"}), patch.object(launcher, "ROOT", self.root), \
                patch.object(sys, "argv", ["launcher", "--play"]), patch.object(launcher, "ensure_menus"), \
                patch.object(launcher.subprocess, "call", return_value=0) as child:
            for value, expected in ((None, None), ("false", None), (1, None), (True, "1"), (False, "0")):
                if value is not None:
                    prefs.write_text(json.dumps(dict(skip_intro=value)))
                self.assertEqual(launcher.main(), 0)
                self.assertEqual(child.call_args.kwargs["env"].get("XEX_SKIP_INTRO"), expected)
                # Managed launches call prepare directly, without a skip_intro argument.
                self.assertEqual(launcher.prepare(self.root, self.opts)[2].get("XEX_SKIP_INTRO"), expected)
        self.assertEqual(config.read_text(), "skip_intro = false # show logos\n[controls]\n")
        config.write_text("[controls]\nskip_intro = false\n")
        self.assertTrue(launcher.native_skip_intro(self.root))

    def test_proton_intro_choice(self):
        self.companion()
        self.opts.renderer = "d3d12"
        for enabled, flag in ((True, "--skip-intro"), (False, "--no-skip-intro")):
            self.opts.skip_intro = enabled
            _, command, env = launcher.prepare(self.root, self.opts)
            self.assertEqual(command[-3:], ["--instance", "7", flag])
            self.assertNotIn("XEX_SKIP_INTRO", env)

    def companion(self):
        windows = self.root / "windows"
        for name in launcher.WINDOWS_FILES:
            file = windows / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes((launcher.PAYLOAD / file.name).read_bytes() if name.endswith(".py") else b"fixture")
        runner = self.base / "umu-run"
        runner.write_bytes(b"fixture")
        runner.chmod(0o700)
        proton = self.base / "Proton installation"
        proton.mkdir()
        (proton / "proton").write_bytes(b"fixture")
        (proton / "proton").chmod(0o700)
        env = patch.dict(os.environ, dict(UMU_RUN=str(runner), PROTONPATH=str(proton), CRACKDOWN_WINDOWS_ROOT=""))
        env.start()
        self.addCleanup(env.stop)
        return windows, runner, proton

    def test_proton_command_and_isolation(self):
        windows, runner, proton = self.companion()
        self.opts.instance = 3
        self.opts.diagnostic = True
        self.native.unlink()
        for renderer in ("d3d12", "d3d11"):
            self.opts.renderer = renderer
            directory, command, env = launcher.prepare(self.root, self.opts)
            self.assertEqual(directory, windows)
            self.assertEqual(command, [str(runner), str(windows / "support/payload/python/python.exe"), "-B",
                                       "support/payload/setup_backend.py", "deck", "--renderer", renderer,
                                       "--instance", "3", "--diagnostic"])
            self.assertEqual(env["PROTONPATH"], str(proton))
            self.assertEqual(env["WINEPREFIX"], str(self.root / ".proton-prefix"))
            self.assertFalse(Path(env["WINEPREFIX"]).exists())
        other = windows.rename(self.base / "External Windows")
        with patch.dict(os.environ, {"CRACKDOWN_WINDOWS_ROOT": str(other)}):
            self.assertEqual(launcher.prepare(self.root, self.opts)[0], other)

    def test_proton_dry_run_checks_local_files_without_launching(self):
        windows, _, _ = self.companion()
        (self.root / "linux-launcher.json").write_text(json.dumps({"renderer": "d3d11", "instance": 4}))
        with patch.object(launcher, "ROOT", self.root), patch.object(sys, "stdout", new_callable=io.StringIO) as out, \
                patch.object(launcher, "ensure_menus") as menus, patch.object(launcher.subprocess, "call") as child:
            with patch.object(sys, "argv", ["launcher", "--dry-run", "--renderer", "d3d12"]):
                self.assertEqual(launcher.main(), 0)
            self.assertIn("preparation pending", out.getvalue())
            self.assertIn("--renderer d3d12 --instance 4", out.getvalue())
            self.assertIn("WINEPREFIX=", out.getvalue())
            self.assertFalse((self.root / ".proton-prefix").exists())
            (windows / "assets").mkdir()
            (windows / "assets/.crackdown-ready-v3.json").write_text("{}")
            (windows / "game/Crackdown.update.dll").write_bytes(b"fixture")
            with patch.object(sys, "argv", ["launcher", "--check"]):
                self.assertEqual(launcher.main(), 0)
            self.assertIn("module present", out.getvalue())
            menus.assert_not_called()
            child.assert_not_called()

    def test_proton_rejects_unavailable_or_incompatible_inputs(self):
        windows, runner, _ = self.companion()
        self.opts.renderer = "d3d11"
        for key, value, expected in (("UMU_RUN", "relative", "umu-run"),
                                     ("PROTONPATH", str(self.base / "missing"), "PROTONPATH"),
                                     ("CRACKDOWN_WINDOWS_ROOT", str(self.root), "separate"),
                                     ("CRACKDOWN_WINDOWS_ROOT", str(self.root / "assets"), "separate")):
            with self.subTest(key=key, value=value), patch.dict(os.environ, {key: value}):
                with self.assertRaisesRegex(ValueError, expected):
                    launcher.prepare(self.root, self.opts)
        with patch.dict(os.environ, {"UMU_RUN": ""}), patch.object(launcher.shutil, "which", return_value=str(runner)):
            self.assertEqual(launcher.prepare(self.root, self.opts)[1][0], str(runner))
        backend = windows / "support/payload/setup_backend.py"
        backend.write_text("old version")
        with self.assertRaisesRegex(ValueError, "differs from this release"):
            launcher.prepare(self.root, self.opts)
        backend.unlink()
        with self.assertRaisesRegex(ValueError, "setup_backend.py"):
            launcher.prepare(self.root, self.opts)

    def test_installed_steam_proton_and_private_prefix(self):
        windows, _, proton = self.companion()
        steam = self.base / "Steam"
        experimental = steam / "steamapps/common/Proton - Experimental"
        experimental.parent.mkdir(parents=True)
        proton.rename(experimental)
        self.opts.renderer = "d3d12"
        with patch.dict(os.environ, {"PROTONPATH": "", "STEAM_COMPAT_CLIENT_INSTALL_PATH": str(steam)}):
            self.assertEqual(launcher.prepare(self.root, self.opts)[2]["PROTONPATH"], str(experimental))
            (self.root / ".proton-prefix").symlink_to(windows, target_is_directory=True)
            with self.assertRaisesRegex(ValueError, "isolated Proton prefix"):
                launcher.prepare(self.root, self.opts)

    def test_proton_uses_native_launch_lock_and_skips_native_menus(self):
        self.companion()
        self.opts.renderer = "d3d11"

        def busy(*args, **kwargs):
            self.opts.renderer = "vulkan"
            with self.assertRaisesRegex(ValueError, "already running"):
                launcher.launch(self.root, self.opts)
            return 0

        with patch.object(launcher, "ensure_menus") as menus, patch.object(launcher.subprocess, "call", side_effect=busy) as child:
            self.assertEqual(launcher.launch(self.root, self.opts), 0)
            child.assert_called_once()
            menus.assert_not_called()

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
        with patch.dict(os.environ, {"XEX_HITCH_TRACE": "1", "XEX_PERF": "1"}):
            _, command, env = launcher.prepare(self.root, self.opts)
        self.assertEqual(command, [str(self.native), "--instance", "2"])
        self.assertNotIn("XEX_HITCH_TRACE", env)
        self.assertNotIn("XEX_PERF", env)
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
