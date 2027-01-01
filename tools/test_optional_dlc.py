"""Offline, isolated add-on install and repair tests. No retail files or game process."""
from contextlib import ExitStack
import hashlib
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "launcher"))
import setup_backend as backend
import game_files
import overlays


class OptionalDLC(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        self.root = Path(stack.enter_context(tempfile.TemporaryDirectory())).resolve()
        self.assets = self.root / "assets"
        self.target = self.assets / ".installed"
        self.target.mkdir(parents=True)
        self.receipt = self.assets / backend.READY
        self.receipt.write_bytes(b"prepared")
        self.packs = []
        for name, rel in (("disc fixture", "default.xex"), ("tu", "title-update/tu6"),
                          ("free", "dlc-packages/free"), ("four-play", "dlc-packages/four")):
            self.packs.append((name, rel, len(name), hashlib.sha256(name.encode()).hexdigest()))
        for name, rel, *_ in self.packs[:2]:
            (self.target / rel).parent.mkdir(exist_ok=True)
            (self.target / rel).write_bytes(name.encode())
        self.free = self.target / self.packs[2][1]
        self.four = self.target / self.packs[3][1]
        self.messages = []
        stack.enter_context(patch.dict(os.environ, RECOMPLAUNCHER_DATA="", CRACKDOWN_DATA=""))
        stack.enter_context(patch.object(backend, "PACKS", self.packs))
        stack.enter_context(patch.object(game_files, "CONTENT", ()))
        self.ready = stack.enter_context(patch.object(backend, "prepared_build", return_value=True))
        self.menu = stack.enter_context(patch.object(overlays, "prepare_dlc_menu"))
        self.menu_ready = stack.enter_context(patch.object(overlays, "dlc_menu_ready", return_value=True))

    def install(self, key, path=None):
        backend.install_dlc(self.root, key, path, self.messages.append)
        self.assertEqual(self.receipt.read_bytes(), b"prepared")

    def test_combined_archive_select_one_then_add_other(self):
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="missing", dlc2="missing"))
        archive = self.assets / "combined.zip"
        with zipfile.ZipFile(archive, "w") as package:
            package.writestr("nested/free", b"free")
            package.writestr("nested/four", b"four-play")
        before = archive.read_bytes()
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="ready", dlc2="ready"))
        self.install("dlc2")
        self.assertEqual(self.four.read_bytes(), b"four-play")
        self.assertFalse(self.free.exists())
        self.menu.assert_not_called()
        self.install("dlc1", archive)
        self.menu.assert_called_once()
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="installed", dlc2="installed"))
        self.assertEqual(archive.read_bytes(), before)
        archive.unlink()
        self.menu_ready.return_value = False
        self.assertEqual(backend.scan_dlc(self.root), dict(dlc1="damaged", dlc2="installed"))
        self.install("dlc1")
        self.assertEqual(self.menu.call_count, 2)
        self.assertEqual(self.free.read_bytes(), b"free")

    def test_repair_keeps_damaged_file_and_other_pack_independent(self):
        self.free.parent.mkdir()
        self.free.write_bytes(b"bad!")
        (self.assets / "four").write_bytes(b"four-play")
        self.install("dlc2")
        backend.verify_dlc(self.root, "dlc2", self.messages.append)
        with self.assertRaisesRegex(backend.WrongInput, "dlc1"):
            backend.verify_dlc(self.root, "dlc1", self.messages.append)
        raw = self.assets / "new pack"
        raw.write_bytes(b"free")
        with self.assertRaisesRegex(backend.WrongInput, "dlc1"):
            self.install("dlc1", self.four)
        self.menu.side_effect = ValueError("menu failed")
        with self.assertRaisesRegex(ValueError, "menu failed"):
            self.install("dlc1")
        self.assertEqual(self.free.read_bytes(), b"bad!")
        self.menu.side_effect = None
        self.install("dlc1")
        self.assertEqual([p.read_bytes() for p in self.assets.glob(".dlc-backup-*/free")], [b"bad!"])
        self.assertEqual(self.free.read_bytes(), raw.read_bytes())
        self.assertEqual(self.four.read_bytes(), b"four-play")

    def test_requires_prepared_base_and_tu6(self):
        raw = self.assets / "free"
        raw.write_bytes(b"free")
        self.ready.return_value = False
        with self.assertRaisesRegex(ValueError, "Prepare"):
            self.install("dlc1")
        self.ready.return_value = True
        (self.target / self.packs[1][1]).unlink()
        with self.assertRaisesRegex(ValueError, "Restore tu"):
            self.install("dlc1")
        self.assertFalse(self.free.exists())

    def test_failed_publication_restores_previous_file(self):
        self.four.parent.mkdir()
        self.four.write_bytes(b"previous")
        (self.assets / "four").write_bytes(b"four-play")
        publish = backend.xdvdfs.publish_noreplace
        def fail_copy(source, dest):
            if dest == self.four and source.read_bytes() == b"four-play":
                raise OSError("disk full")
            publish(source, dest)
        with patch.object(backend.xdvdfs, "publish_noreplace", side_effect=fail_copy):
            with self.assertRaisesRegex(OSError, "disk full"):
                self.install("dlc2")
        self.assertEqual(self.four.read_bytes(), b"previous")
        self.assertEqual(self.receipt.read_bytes(), b"prepared")


if __name__ == "__main__":
    unittest.main()
