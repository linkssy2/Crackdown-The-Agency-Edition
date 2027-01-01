"""Exercise the portable contract with a tiny synthetic disc and isolated data."""
import argparse
import binascii
from contextlib import nullcontext, redirect_stdout
import hashlib
import io
import json
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
import zipfile
import zlib

from test_disc_import import image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
import setup_backend as backend
import build_game
import disc_import
import game_files


def write_rar(path, entries):
    """Write tiny RAR4 stored members using the same CRC fields a reader checks."""
    def header(kind, flags, fields):
        body = struct.pack("<BHH", kind, flags, 7 + len(fields)) + fields
        return struct.pack("<H", zlib.crc32(body) & 0xffff) + body

    with path.open("wb") as archive:
        archive.write(b"Rar!\x1a\x07\x00")
        archive.write(header(0x73, 0, bytes(6)))  # Main header and reserved fields
        for name, data in entries.items():
            name = name.replace("/", "\\").encode("ascii")
            # Windows regular file, stored method 0x30, with data following this header.
            fields = struct.pack("<IIBIIBBHI", len(data), len(data), 2, zlib.crc32(data),
                                 0x50210000, 20, 0x30, len(name), 0x20)
            archive.write(header(0x74, 0x8000, fields + name))
            archive.write(data)
        archive.write(header(0x7b, 0, b""))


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
        self.prepare_runtime = backend.prepare_runtime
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

    def test_update_requires_successful_prepare_before_launch(self):
        pending = self.root / backend.PENDING
        pending.parent.mkdir(exist_ok=True)
        pending.write_bytes(b"Prepare game files after updating.\n")
        self.assertFalse(backend.prepared_build(self.root))
        with self.assertRaisesRegex(ValueError, "finish updating"):
            backend.launch(self.root, True, ())
        self.runtime.side_effect = ValueError("build failed")
        with self.assertRaisesRegex(ValueError, "build failed"):
            self.prepare()
        self.assertTrue(pending.exists())
        self.runtime.side_effect = None
        self.prepare()
        self.assertFalse(pending.exists())

    def write_zip(self, path, entries, compression=zipfile.ZIP_DEFLATED):
        with zipfile.ZipFile(path, "w", compression=compression) as archive:
            for name, data in entries.items():
                archive.writestr(name, data)

    def test_combined_zip_scan_prepare_and_rescan(self):
        self.check_combined_archive("owned packages.zip", self.write_zip)

    def test_combined_rar_scan_prepare_and_rescan(self):
        self.check_combined_archive("owned packages.rar", write_rar)

    def test_compressed_rar5(self):
        # The upstream libarchive test generates 300 known little-endian sample values.
        fixture = ROOT / ".deps/libarchive-3.8.11/libarchive/test/test_read_format_rar5_compressed.rar.uu"
        data = b"".join(binascii.a2b_uu(line) for line in fixture.read_bytes().splitlines()[1:-1])
        sample = b"".join(struct.pack("<I", max(0, k*k - 3*k + 1)) for k in range(1, 301))
        package = ("sample", "test.bin", len(sample), hashlib.sha256(sample).hexdigest())
        archive = self.assets / "test 5 ü.RAR"
        archive.write_bytes(data)
        self.assertEqual(backend.scan_package(package, self.target, self.assets, []), "ready")
        backend.copy_package(archive, 0, package, self.root / "copy")
        self.assertEqual((self.root / "copy").read_bytes(), sample)
        self.assertEqual(archive.read_bytes(), data)

    def test_rar_unsafe_path_and_replacement(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "TU6.rar"
        write_rar(archive, {"../TU6": b"tu"})
        self.assertEqual(backend.scan_assets(self.root)["update"], "invalid")
        write_rar(archive, {"subfolder/TU6": b"tu"})
        def replace_archive(*args):
            disc_import.import_disc(*args)
            write_rar(archive, {"subfolder/TU6": b"xx"})
        with patch.object(backend, "import_disc", side_effect=replace_archive):
            with self.assertRaisesRegex(ValueError, "SHA-256"):
                self.prepare()
        self.assertFalse(self.target.exists() or self.done.exists())
        self.runtime.assert_not_called()

    def check_combined_archive(self, name, write):
        for path in self.assets.glob("raw *"):
            path.unlink()
        write(self.assets / name, {"Update/nested/TU6": b"tu", "Free-For-All/free": b"dlc1",
                                  "Four-Play/payload/four": b"dlc2", "Notes/unrelated.txt": b"notes"})
        def files():
            return {path.relative_to(self.root).as_posix(): path.read_bytes()
                    for path in self.root.rglob("*") if path.is_file()}
        before = files()
        ready = dict(game="ready", update="ready", build="missing")
        self.assertEqual(backend.scan_assets(self.root), ready)
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="ready", dlc2="ready"))
        self.assertEqual(files(), before)
        self.prepare()
        installed = {"default.xex": b"XEX2", "Tracks/Title.dat": b"music", "title-update/TU6": b"tu"}
        expected = dict(before)
        expected.update({"assets/.installed/" + name: data for name, data in installed.items()})
        expected["assets/" + backend.READY] = self.done.read_bytes()
        self.assertEqual(files(), expected)
        self.assertEqual(backend.scan_assets(self.root), dict.fromkeys(ready, "installed") | {"build": "missing"})
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="ready", dlc2="ready"))

    def test_explicit_prepare_accepts_three_zip_paths(self):
        args = ["setup_backend.py", "--root", str(self.root), "prepare"]
        for key, name in (("tu", "TU6"), ("dlc1", "free"), ("dlc2", "four")):
            (self.assets / ("raw " + key)).unlink()
            path = self.root / (key + " package.zip")
            self.write_zip(path, {"contents/" + name: key.encode()})
            args.extend(["--" + key, str(path)])
        with patch.object(sys, "argv", args), patch.object(backend, "exclusive", return_value=nullcontext(())), \
             redirect_stdout(io.StringIO()):
            self.assertEqual(backend.main(), 0)
        for name, expected in (("title-update/TU6", b"tu"), ("dlc-packages/free", b"dlc1"),
                               ("dlc-packages/four", b"dlc2")):
            self.assertEqual((self.target / name).read_bytes(), expected)

    def test_managed_base_ignores_unselected_packs_and_preserves_installed_dlc(self):
        data = self.root / "managed"
        assets = data / "assets"
        assets.mkdir(parents=True)
        self.args.game = self.iso
        self.args.tu = self.assets / "raw tu"
        self.write_zip(assets / "a.zip", {"free": b"dlc1", "four": b"bad"})
        self.write_zip(assets / "b.zip", {"free": b"dlc1"})
        target = assets / ".installed/dlc-packages"
        with patch.dict(os.environ, RECOMPLAUNCHER_DATA=str(data)):
            self.prepare()
            self.assertFalse(target.exists())
            self.args.dlc2 = self.assets / "raw dlc2"
            self.prepare()
            self.assertEqual((target / "four").read_bytes(), b"dlc2")
            self.assertFalse((target / "free").exists())
            (target / "free").write_bytes(b"damaged")
            self.args.dlc2 = None
            self.prepare()
            self.assertEqual((target / "free").read_bytes(), b"damaged")
            self.assertEqual((target / "four").read_bytes(), b"dlc2")

    def test_zip_and_loose_inputs_and_duplicate_archives(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "update.zip"
        self.write_zip(archive, {"TU6": b"tu"})
        states = backend.scan_assets(self.root)
        self.assertEqual(states["update"], "ready")
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="ready", dlc2="ready"))
        duplicate = self.assets / "other.zip"
        self.write_zip(duplicate, {"subfolder/TU6": b"tu"})
        self.assertEqual(backend.scan_assets(self.root)["update"], "multiple")
        duplicate.unlink()
        self.prepare()
        self.assertEqual((self.target / "title-update/TU6").read_bytes(), b"tu")
        self.assertFalse((self.target / "dlc-packages").exists())

    def test_mixed_rar_zip_duplicates_and_explicit_selection(self):
        (self.assets / "raw tu").unlink()
        (self.assets / "raw dlc1").unlink()
        archive = self.assets / "title update.rar"
        write_rar(archive, {"retail/TU6": b"tu"})
        self.write_zip(self.assets / "free.zip", {"free": b"dlc1"})
        states = backend.scan_assets(self.root)
        self.assertEqual(states["update"], "ready")
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="ready", dlc2="ready"))
        duplicate = self.assets / "copy.zip"
        self.write_zip(duplicate, {"one/TU6": b"tu"})
        self.assertEqual(backend.scan_assets(self.root)["update"], "multiple")
        duplicate.unlink()
        self.args.tu = archive.rename(self.root / archive.name)
        self.prepare()
        self.assertEqual((self.target / "title-update/TU6").read_bytes(), b"tu")
        self.assertFalse((self.target / "dlc-packages").exists())

    def test_invalid_named_rar_member_rejected(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "update.rar"
        for kind, data in (("size", b"bad size"), ("digest", b"xx"), ("stored CRC", b"tu")):
            with self.subTest(kind=kind):
                write_rar(archive, {"nested/TU6": data})
                if kind == "stored CRC":
                    raw = bytearray(archive.read_bytes())
                    # This member's data ends just before the seven-byte end header.
                    self.assertEqual(raw[-9:-7], b"tu")
                    raw[-9:-7] = b"tx"
                    archive.write_bytes(raw)
                self.assertEqual(backend.scan_assets(self.root)["update"], "invalid")
                with self.assertRaisesRegex(backend.WrongInput, "wrong-input update"):
                    self.prepare()
                self.assertFalse(self.target.exists() or self.done.exists())

    def test_invalid_named_zip_member_rejected(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "update.zip"
        for kind, data in (("size", b"wrong size"), ("digest", b"xx"), ("stored CRC", b"tu")):
            with self.subTest(kind=kind):
                self.write_zip(archive, {"nested/TU6": data}, zipfile.ZIP_STORED)
                if kind == "stored CRC":
                    raw = archive.read_bytes()
                    # The stored payload immediately precedes the single central directory entry.
                    self.assertEqual(raw.count(b"tuPK\x01\x02"), 1)
                    archive.write_bytes(raw.replace(b"tuPK\x01\x02", b"txPK\x01\x02"))
                self.assertEqual(backend.scan_assets(self.root)["update"], "invalid")
                with self.assertRaisesRegex(backend.WrongInput, "wrong-input update"):
                    self.prepare()
                self.assertFalse(self.target.exists() or self.done.exists())

    def test_zip_unsafe_paths_links_and_broken_archives_do_not_block_good_input(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "bad.zip"
        archive.write_bytes(b"broken")
        self.assertEqual(backend.scan_assets(self.root)["update"], "invalid")
        link = zipfile.ZipInfo("folder/TU6")
        link.create_system = 3
        link.external_attr = 0o120777 << 16
        self.write_zip(archive, {"../../TU6": b"tu", r"C:\TU6": b"tu", link: b"tu"})
        self.assertEqual(backend.scan_assets(self.root)["update"], "invalid")
        self.write_zip(self.assets / "update.ZIP", {"nested/renamed": b"tu"})
        self.assertEqual(backend.scan_assets(self.root)["update"], "ready")
        self.prepare()
        self.assertEqual((self.target / "title-update/TU6").read_bytes(), b"tu")
        self.assertFalse((self.root / "TU6").exists())

    def test_zip_replaced_during_disc_import_does_not_publish(self):
        (self.assets / "raw tu").unlink()
        archive = self.assets / "update.zip"
        self.write_zip(archive, {"TU6": b"tu"})
        def change_input(*args):
            disc_import.import_disc(*args)
            self.write_zip(archive, {"TU6": b"xx"})
        with patch.object(backend, "import_disc", side_effect=change_input):
            with self.assertRaisesRegex(ValueError, "SHA-256"):
                self.prepare()
        self.assertFalse(self.target.exists() or self.done.exists())
        self.runtime.assert_not_called()

    def test_scan_reports_loose_inputs_before_checking_disc_without_writes(self):
        events = []
        def verify(source, manifest):
            events.append("disc verification")
            disc_import.import_disc(source, manifest)
        with patch.object(backend, "import_disc", side_effect=verify), \
             patch.object(backend, "exclusive", side_effect=AssertionError("scan attempted to lock")), \
             patch.object(sys, "argv", ["setup_backend.py", "--root", str(self.root), "scan"]), \
             patch("builtins.print", side_effect=lambda line, **_: events.append(line)):
            self.assertEqual(0, backend.main())
        self.assertEqual(events, ["asset update ready",
                                  "disc verification", "asset game ready", "asset build missing"])
        self.runtime.assert_not_called()
        self.assertFalse(self.done.exists() or self.target.exists() or (self.root / ".launcher.lock").exists())

    def test_scan_identifies_wrong_missing_and_duplicate_inputs(self):
        (self.assets / "TU6").write_bytes(b"incorrect file")
        (self.assets / "raw tu").unlink()
        (self.assets / "raw dlc1").rename(self.assets / "other")
        (self.assets / "duplicate").write_bytes(b"dlc1")
        (self.assets / "raw dlc2").unlink()
        (self.assets / "extra.iso").touch()
        states = backend.scan_assets(self.root)
        self.assertEqual(states["game"], "multiple")
        self.assertEqual(states["update"], "invalid")
        self.assertEqual(backend.scan_dlc(self.root)["dlc1"], "multiple")
        (self.assets / "extra.iso").unlink()
        self.iso.write_bytes(b"truncated")
        (self.assets / "other").unlink()
        (self.assets / "duplicate").unlink()
        states = backend.scan_assets(self.root)
        self.assertEqual(states["game"], "invalid")
        self.assertEqual(backend.scan_dlc(self.root)["dlc2"], "missing")

    def test_scan_extracted_inputs_and_existing_installs(self):
        folder = self.assets / "My Disc"
        folder.mkdir()
        disc_import.import_disc(self.iso, backend.MANIFEST, folder)
        self.iso.unlink()
        (self.assets / "raw tu").rename(folder / "TU6")
        loose = dict(game="ready", update="ready", build="missing")
        self.assertEqual(backend.scan_assets(self.root), loose)
        self.prepare()
        installed = dict.fromkeys(loose, "installed")
        installed["build"] = "missing"
        self.assertEqual(backend.scan_assets(self.root), installed)
        package = self.root / "package"
        package.mkdir()
        self.assertEqual(backend.scan_assets(package), dict.fromkeys(loose, "missing"))
        self.assertFalse((package / "assets").exists())
        assets = package / "assets"
        assets.mkdir()
        (assets / "SETUP.txt").touch()
        self.assertEqual(backend.scan_assets(package), installed)
        (assets / "loose.iso").write_bytes(image())
        states = backend.scan_assets(package)
        self.assertEqual(states, dict(dict.fromkeys(loose, "missing"), game="ready"))
        (self.target / "dlc-packages").mkdir()
        (self.target / "dlc-packages/free").write_bytes(b"bad")
        self.assertEqual(backend.scan_dlc(self.root)["dlc1"], "damaged")
        self.assertEqual(backend.scan_assets(self.root), installed)
        for path in self.target.iterdir():
            path.rename(self.assets / path.name)
        self.target.rmdir()
        self.assertEqual(backend.scan_assets(self.root), installed)
        self.assertEqual(backend.scan_dlc(self.root)["dlc1"], "damaged")

    def test_scan_requires_reusable_module_and_overlays(self):
        import overlays
        self.prepare()
        game = self.root / "game" if backend.WINDOWS else self.root
        header = game / "compiler/include/cpu/ppc_vmx.h"
        header.parent.mkdir(parents=True)
        header.write_bytes(b"header")
        host, module = game / build_game.HOST, game / build_game.MODULE
        host.write_bytes(b"host")
        os.utime(host, (1, 1))
        module.write_bytes(b"module")
        marker = json.loads(self.done.read_text())
        build = build_game.guest_identity(game, None)
        marker["build"] = dict(build, module=build_game.digest(module))
        self.done.write_text(json.dumps(marker))
        with patch.object(overlays, "overlays_ready", return_value=True) as overlay_check:
            self.assertEqual(backend.scan_assets(self.root)["build"], "ready")
            overlay_check.return_value = False
            self.assertEqual(backend.scan_assets(self.root)["build"], "missing")
            overlay_check.return_value = True
            module.write_bytes(b"stale")
            self.assertEqual(backend.scan_assets(self.root)["build"], "missing")
        (self.target / "default.xex").unlink()
        self.assertEqual(backend.scan_assets(self.root)["game"], "invalid")

    def test_auto_prepare_and_repeat_without_inputs(self):
        self.prepare()
        self.assertTrue(self.done.is_file())
        self.assertFalse((self.target / "dlc-packages").exists())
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

    def test_managed_data_is_independent_and_reused(self):
        data = self.root / "recompdata" / "Player 1"
        self.args.game = self.iso
        self.args.tu = self.assets / "raw tu"
        with patch.dict(os.environ, RECOMPLAUNCHER_DATA=str(data)):
            self.prepare()
            marker = data / "assets" / backend.READY
            self.assertTrue(marker.is_file())
            self.assertTrue((data / "assets/.installed/default.xex").is_file())
            self.assertFalse((data / "assets/.installed/dlc-packages").exists())
            self.assertFalse(self.done.exists())
            self.assertFalse(self.target.exists())
            self.assertEqual(backend.game_paths(self.root)[1], data)
            self.args = argparse.Namespace(game=None, tu=None, dlc1=None, dlc2=None)
            self.prepare()
            with patch("overlays.prepare_overlays", side_effect=ValueError("interrupted")):
                with self.assertRaisesRegex(ValueError, "interrupted"):
                    self.prepare_runtime(self.root, data / "assets/.installed", marker, print, None)
            self.assertFalse(marker.exists())
            self.prepare()
            self.assertTrue(marker.is_file())

    def test_invalid_managed_data_never_falls_back(self):
        for path in ("relative", str(self.root), str(self.assets), str(self.root / "game")):
            with patch.dict(os.environ, RECOMPLAUNCHER_DATA=path), self.assertRaises(ValueError):
                self.prepare()
        self.assertFalse(self.done.exists())

    def test_already_running(self):
        # Exercise contention between two setup processes independently of live games.
        with patch.object(backend, "game_running", return_value=False), backend.exclusive(self.root):
            child = subprocess.run([sys.executable, "-B", backend.__file__, "--root", str(self.root),
                                    "launch", "--dry-run"], capture_output=True, text=True, timeout=20)
        self.assertNotEqual(0, child.returncode)
        self.assertIn("already running", child.stderr)

    @unittest.skipUnless(os.name == "nt", "Windows process guard")
    def test_windows_install_lock(self):
        import msvcrt
        # A different prefix cannot see the named mutex but uses the same files.
        with patch.object(backend, "game_running", return_value=False):
            with (self.root / ".launcher.lock").open("a+b") as other:
                msvcrt.locking(other.fileno(), msvcrt.LK_NBLCK, 1)
                with self.assertRaisesRegex(ValueError, "Cannot lock"), backend.exclusive(self.root):
                    self.fail("Competing installation lock ignored")
            with self.assertRaisesRegex(RuntimeError, "startup failure"), backend.exclusive(self.root):
                raise RuntimeError("startup failure")
            with backend.exclusive(self.root):
                pass

    @unittest.skipUnless(os.name == "nt", "Windows process guard")
    def test_running_game_blocks_windows_setup(self):
        with patch.object(backend, "game_running", return_value=True):
            with self.assertRaisesRegex(ValueError, "Close the running game"), backend.exclusive(self.root):
                self.fail("Entered setup while a game was running.")

    def test_managed_windows_command_and_exit(self):
        self.prepare()
        game = self.root / "game"
        game.mkdir()
        for name in ("Crackdown.exe", "Crackdown.update.dll", "dxcompiler.dll", "dxil.dll",
                     "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll"):
            (game / name).write_bytes(b"fixture")
        inherited = {"XEX_HITCH_TRACE": "bogus", "XEX_PERF": "1",
                     "SDL_AUDIO_DRIVER": "DuMmY", "SDL_AUDIODRIVER": "DUMMY"}
        with patch.object(backend, "WINDOWS", True), patch.dict(os.environ, inherited), \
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
            for key, value in inherited.items():
                self.assertNotIn(key, env)
                self.assertEqual(os.environ[key], value)
            self.assertEqual(env["XEX_DIAGNOSTICS"], "0")
            self.assertNotIn("XEX_SKIP_INTRO", env)
            prefs = self.root / "launcher/preferences.ini"
            prefs.parent.mkdir(exist_ok=True)
            for value, expected in (("0", "0"), ("1", "1"), ("10", None)):
                prefs.write_text(f"minimize=1\nskip_intro={value}\n")
                backend.launch(self.root, False, ())
                self.assertEqual(spawn.call_args.kwargs["env"].get("XEX_SKIP_INTRO"), expected)

    def test_deck_prepare_and_play(self):
        import overlays
        game = self.root / "game"
        vmx = game / "compiler/include/cpu/ppc_vmx.h"
        vmx.parent.mkdir(parents=True)
        vmx.write_bytes(b"header")
        host, module = game / "Crackdown.exe", game / "Crackdown.update.dll"
        for name in ("Crackdown.exe", "dxcompiler.dll", "dxil.dll", "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll"):
            (game / name).write_bytes(b"fixture")
        os.utime(host, (1, 1))
        def prepare_runtime(root, assets, marker, say, log):
            module.write_bytes(b"compiled")
            build = build_game.guest_identity(game, None)
            build["module"] = build_game.digest(module)
            return build, False
        self.runtime.side_effect = prepare_runtime
        def run(*args):
            command = ["setup_backend.py", "--root", str(self.root), "deck", *args]
            with patch.object(sys, "argv", command), redirect_stdout(io.StringIO()) as output:
                status = backend.main()
            return status, output.getvalue()
        with patch.object(backend, "WINDOWS", True), patch.object(build_game, "WINDOWS", True), \
             patch.object(build_game, "HOST", host.name), patch.object(build_game, "MODULE", module.name), \
             patch.object(backend, "exclusive", side_effect=lambda root: nullcontext(())), \
             patch.object(overlays, "overlays_ready", return_value=True), \
             patch.object(backend.subprocess, "call", return_value=47) as spawn, \
             patch.dict(os.environ, {"XEX_HITCH_TRACE": "bogus", "XEX_PERF": "1", "XEX_DIAGNOSTICS": "1"}):
            with self.assertRaisesRegex(ValueError, "need preparation"):
                run("--dry-run")
            self.assertFalse(self.done.exists())
            code, _ = run("--renderer", "d3d12")
            self.assertEqual(code, 47)
            self.assertEqual(spawn.call_args.args[0], [str(host), "--instance", "7", "--deck", "--renderer", "d3d12"])
            self.assertEqual(spawn.call_args.kwargs["cwd"], game)
            self.assertEqual(spawn.call_args.kwargs["env"]["XEX_LANE_VERTEX_REUSE"], "0")
            self.assertEqual(spawn.call_args.kwargs["env"]["XEX_DIAGNOSTICS"], "0")
            self.assertNotIn("XEX_HITCH_TRACE", spawn.call_args.kwargs["env"])
            self.assertNotIn("XEX_PERF", spawn.call_args.kwargs["env"])
            self.assertTrue(self.done.is_file())
            self.iso.unlink()
            with patch.object(backend, "install", side_effect=AssertionError("unnecessary preparation")):
                code, output = run("--dry-run", "--instance", "2", "--renderer", "vulkan")
                self.assertEqual(code, 0)
                self.assertEqual(json.loads(output), [str(host), "--instance", "2", "--deck", "--renderer", "vulkan"])
                self.assertEqual(spawn.call_count, 1)
                run("--diagnostic")  # Omit the override to use saved renderer settings.
                self.assertEqual(spawn.call_args.args[0], [str(host), "--instance", "7", "--deck"])
                self.assertEqual(spawn.call_args.kwargs["env"]["XEX_DIAGNOSTICS"], "1")
                self.assertEqual(spawn.call_args.kwargs["env"]["XEX_HITCH_TRACE"], "1")
                self.assertNotIn("XEX_PERF", spawn.call_args.kwargs["env"])
                run()
                self.assertEqual(spawn.call_args.kwargs["env"]["XEX_DIAGNOSTICS"], "0")
                self.assertNotIn("XEX_HITCH_TRACE", spawn.call_args.kwargs["env"])
                self.assertNotIn("XEX_PERF", spawn.call_args.kwargs["env"])
                self.assertEqual(os.environ["XEX_HITCH_TRACE"], "bogus")
                self.assertEqual(os.environ["XEX_PERF"], "1")
                prefs = self.root / "launcher/preferences.ini"
                prefs.parent.mkdir(exist_ok=True)
                prefs.write_text("skip_intro=0\n")
                for flags, expected in (((), "0"), (("--skip-intro",), "1"), (("--no-skip-intro",), "0")):
                    run(*flags)
                    self.assertEqual(spawn.call_args.kwargs["env"]["XEX_SKIP_INTRO"], expected)
            self.assertEqual(self.runtime.call_count, 1)
            module.write_bytes(b"damaged")
            with self.assertRaisesRegex(ValueError, "need preparation"):
                run("--dry-run")
            self.assertEqual(run("--renderer", "d3d11")[0], 47)
            self.assertEqual(self.runtime.call_count, 2)
            self.assertEqual(module.read_bytes(), b"compiled")
            self.assertFalse((game / "settings.toml").exists())

class Contracts(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows process enumeration")
    def test_windows_process_snapshot(self):
        import ctypes
        for names, error, expected in ((["Crackdown.exe.bak", "other.exe"], 18, False),
                                       (["other.exe", "CRACKDOWN.EXE"], 18, True),
                                       (["other.exe"], 5, None)):
            with self.subTest(names=names, error=error):
                processes = iter(names)
                def read(snapshot, entry):
                    name = next(processes, None)
                    if name is None:
                        ctypes.set_last_error(error)
                        return False
                    entry._obj.exe = name
                    return True
                kernel = Mock()
                kernel.CreateToolhelp32Snapshot.return_value = 42
                kernel.Process32FirstW.side_effect = read
                kernel.Process32NextW.side_effect = read
                if expected is None:
                    with self.assertRaises(OSError):
                        backend.game_running(kernel)
                else:
                    self.assertEqual(backend.game_running(kernel), expected)
                kernel.CloseHandle.assert_called_once()
                self.assertEqual(kernel.CloseHandle.call_args.args[0].value, 42)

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
        data = json.loads((ROOT / "recomplauncher.json").read_bytes())
        release = json.loads((ROOT / "launcher/release.json").read_bytes())
        self.assertNotIn("repo", data)
        self.assertTrue(data["settings"])
        programs = [f"Crackdown-The-Agency-Edition-{release['version']}-Linux-x86_64.AppImage",
                    "Play Crackdown.exe", "linux/recomplauncher.sh"]
        self.assertEqual(data["prepare"]["program"], programs)
        self.assertEqual(data["start"], dict(program=programs, opens="game", args=["launch"]))
        self.assertEqual([p["sha256"] for p in data["inputs"][1:]], [p[3] for p in backend.PACKS[1:]])
        self.assertEqual([(p["id"], p.get("optional")) for p in data["inputs"] if p["role"] == "dlc"],
                         [("dlc1", True), ("dlc2", True)])
        self.assertEqual(data["prepare"]["args"], ["prepare", "--game={input:game}", "--tu={input:update}",
                                                  "--dlc1={input:dlc1}", "--dlc2={input:dlc2}"])
        self.assertTrue(data["prepare"]["keeps_copy"])
        self.assertEqual(data["prepare"]["done"], ["{data}/assets/" + backend.READY])
        self.assertEqual(data["folders"]["game"], [{"path": "{data}/assets/.installed"}])
        self.assertEqual(data["saves"], ["{data}/hdd7/hdd/Content/E000000000000001/4D5307DC/00000001",
                                        "{data}/hdd7/profile.bin", "{data}/hdd7/achievements.bin", "{data}/settings.toml"])
        self.assertEqual(data["config"][0]["file"], [{"path": data["saves"][-1]}])


if __name__ == "__main__":
    unittest.main()
