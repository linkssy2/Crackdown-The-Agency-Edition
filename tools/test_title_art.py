"""Exercise launcher art discovery using only synthetic disc bytes."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from launcher import title_art as art
from disc_import import xdvdfs


class TitleArtTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.assets = Path(tmp.name).resolve() / "Test assets"
        self.assets.mkdir()
        self.images = {k: b"\x89PNG" + k.encode() for k in art.IMAGES}
        self.scene = art.xzp.build((v, self.images[k]) for k, v in art.IMAGES.items())
        pin = patch.object(art, "PIN", (len(self.scene), hashlib.sha256(self.scene).hexdigest()))
        pin.start()
        self.addCleanup(pin.stop)

    def folder(self, root):
        folder = root / "xuifrontend"
        folder.mkdir(parents=True)
        (root / "default.xex").touch()
        path = folder / "SCENE.XZP"
        path.write_bytes(self.scene)
        return path

    def test_extracted_folder_and_installed(self):
        for path in (self.assets / "Game folder", self.assets, self.assets / ".installed"):
            scene = self.folder(path)
            self.assertEqual(art.artwork(self.assets), self.images)
            self.assertEqual(art.artwork(path), self.images)
            self.assertEqual(len(art.signature(self.assets)), 1)
            scene.write_bytes(bytes(len(self.scene)))
            with patch.object(art.xzp, "parse", side_effect=AssertionError):
                self.assertEqual(art.artwork(self.assets), {})

    def test_iso_and_changes(self):
        s = xdvdfs.SECTOR
        iso = self.assets / "Game.ISO"
        initial = art.signature(self.assets)
        self.assertEqual(art.artwork(self.assets), {})
        iso.write_bytes(b"invalid")
        invalid = art.signature(self.assets)
        self.assertNotEqual(initial, invalid)
        self.assertEqual(art.artwork(self.assets), {})
        data = bytearray(36 * s)
        data[32*s:32*s+20] = data[33*s-20:33*s] = xdvdfs.MAGIC
        struct.pack_into("<II", data, 32*s+20, 33, 64)
        struct.pack_into("<HHIIBB11s", data, 33*s, 0, 0, 34, 64, 0x10, 11, b"XUIFrontEnd")
        struct.pack_into("<HHIIBB9s", data, 34*s, 0, 0, 35, len(self.scene), 0x20, 9, b"Scene.xzp")
        data[35*s:35*s+len(self.scene)] = self.scene
        iso.write_bytes(data)
        with patch.object(Path, "open", side_effect=AssertionError):
            self.assertNotEqual(invalid, art.signature(self.assets))
        self.assertEqual(art.artwork(self.assets), self.images)
        self.assertEqual(iso.read_bytes(), data)
        self.assertEqual(list(self.assets.iterdir()), [iso])
        iso.unlink()
        self.assertEqual(initial, art.signature(self.assets))

    def test_reject_invalid_pin_or_missing_entry(self):
        self.folder(self.assets)
        with patch.object(art, "PIN", None):
            self.assertEqual(art.artwork(self.assets), {})
        with patch.dict(art.IMAGES, logo="missing.png"):
            self.assertEqual(art.artwork(self.assets), {})

    def test_source_pin_only_when_manifest_missing(self):
        missing = self.assets / "manifest.json"
        with patch.object(art, "MANIFEST", missing):
            self.assertIsNotNone(art._scene_pin())
            with patch.object(Path, "read_bytes", return_value=b"{}"):
                self.assertIsNone(art._scene_pin())
            missing.write_bytes(b"{}")
            self.assertIsNone(art._scene_pin())


if __name__ == "__main__":
    unittest.main()
