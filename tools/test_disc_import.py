"""Synthetic disc-import tests. No game or personal files used."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from launcher import disc_import as disc


def image():
    sector = disc.xdvdfs.SECTOR
    data = bytearray(37 * sector)
    data[32 * sector:32 * sector + 20] = disc.xdvdfs.MAGIC
    data[33 * sector - 20:33 * sector] = disc.xdvdfs.MAGIC
    struct.pack_into("<II", data, 32 * sector + 20, 33, 96)
    struct.pack_into("<HHIIBB11s", data, 33 * sector, 0, 8, 35, 4, 0x20, 11, b"Default.xex")
    struct.pack_into("<HHIIBB6s", data, 33 * sector + 32, 0, 0, 34, 64, 0x10, 6, b"Tracks")
    struct.pack_into("<HHIIBB9s", data, 34 * sector, 0, 0, 36, 5, 0x20, 9, b"Title.dat")
    data[35 * sector:35 * sector + 4] = b"XEX2"
    data[36 * sector:36 * sector + 5] = b"music"
    return data


class ImportTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.iso = self.root / "game disc.iso"
        self.iso.write_bytes(image())
        self.manifest = self.root / "disc-manifest.json"
        expected = {key: [len(value), hashlib.sha256(value).hexdigest()]
                    for key, value in (("default.xex", b"XEX2"), ("Tracks/Title.dat", b"music"))}
        raw = (json.dumps(expected, sort_keys=True, indent=2) + "\n").encode()
        pin = patch.object(disc, "MANIFEST_SHA256", hashlib.sha256(raw).hexdigest())
        pin.start()
        self.addCleanup(pin.stop)
        disc._generate(self.iso, self.manifest)
        self.stage = self.root / "fresh stage"
        self.stage.mkdir()

    def test_iso_to_folder_and_recheck(self):
        progress = []
        disc.import_disc(self.iso, self.manifest, self.stage, lambda f, _: progress.append(f))
        self.assertEqual(progress, [0.0, 4 / 9, 1.0])
        self.assertIn("default.xex", [p.name for p in self.stage.iterdir()])
        self.assertEqual((self.stage / "Tracks/Title.dat").read_bytes(), b"music")
        for directory in ("title-update", "dlc-packages"):
            (self.stage / directory).mkdir()
            (self.stage / directory / "payload").write_bytes(b"extra")
        disc.import_disc(self.stage, self.manifest)
        self.assertEqual(self.iso.read_bytes(), image())

    def test_folder_import_uses_manifest_spelling_and_excludes_extras(self):
        source = self.root / "extracted"
        (source / "tracks").mkdir(parents=True)
        (source / "tracks/Title.DAT").write_bytes(b"music")
        (source / "Default.xex").write_bytes(b"XEX2")
        (source / "unknown").write_bytes(b"ignored")
        disc.import_disc(source, self.manifest, self.stage)
        self.assertEqual({p.relative_to(self.stage).as_posix() for p in self.stage.rglob("*") if p.is_file()},
                         {"Tracks/Title.dat", "default.xex"})
        self.assertEqual((self.stage / "Tracks/Title.dat").read_bytes(), b"music")

    def test_reject_missing_truncated_and_corrupt_files(self):
        disc.import_disc(self.iso, self.manifest, self.stage)
        target = self.stage / "Tracks/Title.dat"
        target.unlink()
        with self.assertRaisesRegex(ValueError, "Missing"):
            disc.import_disc(self.stage, self.manifest)
        for payload in [b"", b"other"]:
            target.write_bytes(payload)
            with self.assertRaises(ValueError):
                disc.import_disc(self.stage, self.manifest)
            self.assertEqual(target.read_bytes(), payload)

    def test_reject_corrupt_and_truncated_iso(self):
        data = image()
        data[35 * disc.xdvdfs.SECTOR] ^= 1
        for payload in (data, data[:-4096]):
            self.iso.write_bytes(payload)
            with self.assertRaises(ValueError):
                disc.import_disc(self.iso, self.manifest)

    def test_no_overwrite_and_pinned_manifest(self):
        marker = self.stage / "mine"
        marker.write_bytes(b"mine")
        with self.assertRaisesRegex(ValueError, "empty"):
            disc.import_disc(self.iso, self.manifest, self.stage)
        self.assertEqual(marker.read_bytes(), b"mine")
        self.manifest.write_bytes(b"{}")
        with self.assertRaisesRegex(ValueError, "manifest"):
            disc.import_disc(self.iso, self.manifest)
        with self.assertRaises(FileExistsError):
            disc._generate(self.iso, self.manifest)

    def test_reject_redirected_paths(self):
        disc.import_disc(self.iso, self.manifest, self.stage)
        (self.stage / "Tracks").rename(self.root / "elsewhere")
        try:
            (self.stage / "Tracks").symlink_to(self.root / "elsewhere", target_is_directory=True)
        except OSError as err:
            self.skipTest(str(err))
        with self.assertRaisesRegex(ValueError, "Redirected"):
            disc.import_disc(self.stage, self.manifest)


if __name__ == "__main__":
    unittest.main()
