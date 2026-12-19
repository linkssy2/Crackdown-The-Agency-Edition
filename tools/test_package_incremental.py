"""Check ranged update assets against disposable standalone packages."""
from hashlib import sha256
import io
import json
from pathlib import Path
import shutil
import sys
import tarfile
import tempfile
import unittest
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_incremental import SUMS, bootstrap, build


class IndexTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def test_compiler_staging_checks_both_sources_and_generated_overrides(self):
        from package_linux import ROOT, compiler_inputs
        compiler = self.root / "compiler"
        generated = self.root / "generated"
        shutil.copytree(ROOT / "config", compiler / "config")
        (generated / "game").mkdir(parents=True)
        (generated / "game/overrides.txt").write_bytes(b"12345678\n")
        (compiler / "config/game.overrides").write_bytes(b"12345678\n")
        staged = dict(compiler_inputs(compiler, generated))
        for name in ("game.toml", "building_slots.toml", "game.overrides"):
            file = staged["compiler/config/" + name]
            self.assertEqual(file, compiler / "config" / name)
            data = file.read_bytes()
            file.write_bytes(data + b"stale")
            with self.assertRaisesRegex(ValueError, "Stale compiler configuration " + name):
                list(compiler_inputs(compiler, generated))
            file.write_bytes(data)

    def test_bootstrap_only_adds_a_separate_folder(self):
        path = bootstrap(self.root)
        with zipfile.ZipFile(path) as archive:
            names = {f"Crackdown-Update/{name}" for name in (
                "check_updates.py", "incremental.py", "Update Windows.cmd", "Update Linux.sh")}
            self.assertEqual(set(archive.namelist()), names)
            self.assertIsNone(archive.testzip())
        with self.assertRaises(FileExistsError):
            bootstrap(self.root)

    def package(self, windows, extra=None, change=None, stored=False):
        path = self.root / ("bundle.zip" if windows else "bundle.tar.gz")
        payload = "support/payload/" if windows else "payload/"
        files = {payload + "release.json": b'{"repo":"team/game","version":"1.0.1"}',
                 payload + "setup_backend.py": b"data" * 300000, "assets/SETUP.txt": b""}
        if extra:
            files.update(extra)
        # The client must reconstruct the original order, even if the archive differs.
        files[SUMS] = "".join(f"{sha256(data).hexdigest()}  {name}\n"
                              for name, data in reversed(files.items())).encode()
        if change:
            change(files)
        if windows:
            with zipfile.ZipFile(path, "w") as archive:
                for name, data in files.items():
                    item = zipfile.ZipInfo("bundle/" + name)
                    item.extra = b"\x00\x80\x02\x00AB"
                    if name != SUMS and not stored:
                        item.compress_type = zipfile.ZIP_DEFLATED
                    archive.writestr(item, data)
        else:
            with tarfile.open(path, "w:gz") as archive:
                for name, data in files.items():
                    item = tarfile.TarInfo("bundle/" + name)
                    item.size = len(data)
                    archive.addfile(item, io.BytesIO(data))
        return path, files

    def test_exact_ranges_and_order(self):
        for platform in ("Windows", "Linux"):
            windows = platform == "Windows"
            archive, files = self.package(windows)
            output = self.root / platform
            index = build(archive, output)
            self.assertEqual(index.name, f"Crackdown-{platform}.update.json")
            doc = json.loads(index.read_bytes())
            rows = doc.pop("files")
            asset = archive if windows else output / "Crackdown-Linux.update.bin"
            self.assertEqual(doc, dict(format=1, platform=platform, version="1.0.1", repo="team/game",
                                       size=asset.stat().st_size, asset=asset.name))
            self.assertEqual(len(list(output.iterdir())), 1 if windows else 2)
            expected = files.pop(SUMS)
            self.assertEqual("".join(f"{row[1]}  {row[0]}\n" for row in rows).encode(), expected)
            with asset.open("rb") as stream:
                for name, digest, size, offset, packed in rows:
                    stream.seek(offset)
                    decoder = zlib.decompressobj(-15)
                    data = decoder.decompress(stream.read(packed))
                    self.assertTrue(decoder.eof and not decoder.unused_data)
                    self.assertEqual(data, files.pop(name))
                    self.assertEqual((digest, size), (sha256(data).hexdigest(), len(data)))
            self.assertFalse(files)
            before = {file: file.read_bytes() for file in output.iterdir()}
            with self.assertRaises(FileExistsError):
                build(archive, output)
            self.assertEqual(before, {file: file.read_bytes() for file in output.iterdir()})

    def test_reject_invalid_packages_and_remove_partial_output(self):
        output = self.root / "out"
        for windows in (True, False):
            payload = "support/payload/" if windows else "payload/"
            for case in (dict(extra={"../escape": b"x"}), dict(extra={"mods/player.dat": b"x"}),
                         dict(extra={payload + "release.json": b'{"version":"2.0"}'}),
                         dict(change=lambda files: files.pop(SUMS)),
                         dict(change=lambda files: files.update({"assets/SETUP.txt": b"mismatch"})),
                         dict(change=lambda files: files.update({SUMS: files[SUMS] + files[SUMS]})),
                         dict(change=lambda files: files.update({SUMS: files[SUMS].split(b"\n", 1)[1]}))):
                with self.subTest(windows=windows, case=case):
                    archive, _ = self.package(windows, **case)
                    with self.assertRaises(ValueError):
                        build(archive, output)
                    self.assertEqual([], list(output.iterdir()))
        with self.assertRaises(ValueError):
            build(self.package(True, stored=True)[0], output)

    def test_inconsistent_local_header(self):
        archive, _ = self.package(True)
        data = bytearray(archive.read_bytes())
        data[18] ^= 1  # Local compressed size differs from the central directory.
        archive.write_bytes(data)
        with self.assertRaisesRegex(ValueError, "Unsupported ZIP"):
            build(archive, self.root)

    def test_multiple_package_roots(self):
        archive, _ = self.package(True)
        archive.write_bytes(archive.read_bytes().replace(b"bundle/assets/", b"second/assets/"))
        with self.assertRaisesRegex(ValueError, "Unexpected or duplicate"):
            build(archive, self.root)


if __name__ == "__main__":
    unittest.main()
