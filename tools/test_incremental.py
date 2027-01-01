"""Offline release, range and transactional upgrade checks. No installed games required."""
from contextlib import contextmanager, redirect_stdout
from hashlib import sha256
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "launcher"))
import incremental as update
import check_updates

COMMIT = "1a" * 20
RAW = f"/linkssy4/crackdown-the-agency-edition/-/raw/{COMMIT}/v0.1.4/"


def asset_link(name):
    return dict(name=name, url=f"https://gitlab.com{RAW}{name}?inline=false")


def identity(version):
    return json.dumps(dict(repo=update.REPO, version=version)).encode()


def checksum(data):
    return sha256(data).hexdigest()


def manifest(files):
    return "".join(f"{checksum(data)}  {name}\n" for name, data in files.items()).encode()


class Upgrades(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.payload = update.PAYLOAD
        self.release = self.payload + "release.json"
        self.retired = self.payload + "retired.py"
        self.modified = self.payload + "obsolete.py"
        self.unchanged = self.payload + "check_updates.py"
        self.host = "game/Crackdown.exe" if os.name == "nt" else "Crackdown"
        self.old = {name: name.encode() for name in (
            "recomplauncher.json", "assets/SETUP.txt", "mods/Read me.txt",
            self.unchanged, self.retired, self.modified, self.payload + "setup_backend.py")}
        for name in (["Crackdown Launcher.exe", "Play Crackdown.exe", self.host, self.payload + "python/python.exe"]
                     if os.name == "nt" else update.EXECUTABLES):
            self.old[name] = name.encode()
        self.old[self.release] = identity("0.1.3")
        self.new = dict(self.old)
        del self.new[self.retired], self.new[self.modified]
        self.new[self.release] = identity("0.1.4")
        self.new[self.host] = b"new host" * 400000
        self.new[self.payload + "incremental.py"] = b""
        self.keep = ["assets/.installed/default.xex", "assets/Disc.iso", "assets/.crackdown-ready-v3.json",
                     "assets/title-update/TU", "assets/dlc-packages/pack", "mods/judge-dredd/enabled",
                     "mods/other.txt", "game/hdd7/profile.bin", "game/hdd2/test", "hdd/save",
                     "hdd8/test", "game/settings.toml", "settings.toml", "linux-launcher.json",
                     "launcher/preferences.ini", "game/cache/world-v1.bin", "game/Crackdown.update.dll",
                     "other.txt", self.payload + "mine.txt", self.modified]
        for name, data in self.old.items():
            self.put(name, data)
        self.put(update.SUMS, manifest(self.old))
        for name in self.keep:
            self.put(name, b"local data")
        self.requests = []
        self.publish()

    def put(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def snapshot(self):
        return {p.relative_to(self.root).as_posix(): p.read_bytes() for p in self.root.rglob("*") if p.is_file()}

    def publish(self):
        self.blob = bytearray()
        self.rows = []
        for name, data in self.new.items():
            encoder = zlib.compressobj(wbits=-15)
            packed = encoder.compress(data) + encoder.flush()
            self.rows.append([name, checksum(data), len(data), len(self.blob), len(packed)])
            self.blob += packed
        self.archive_name = ("Crackdown-The-Agency-Edition-0.1.4-Windows.zip" if os.name == "nt"
                             else "Crackdown-Linux.update.bin")
        self.index = json.dumps(dict(format=1, platform=update.PLATFORM, version="0.1.4", repo=update.REPO,
                                     asset=self.archive_name, size=len(self.blob), files=self.rows[::-1])).encode()
        self.index_name = update.update_index(update.PLATFORM)
        self.pointers = {self.index_name: dict(size=len(self.index), digest=checksum(self.index)),
                         self.archive_name: dict(size=len(self.blob), digest=checksum(self.blob))}
        self.available = dict(tag_name="v0.1.4", assets=dict(links=[asset_link(self.index_name), asset_link(self.archive_name)]))

    def pointer(self, path, limit):
        self.assertEqual(limit, 1024)
        name = path.split("%2F")[-1].split("/")[0]
        self.assertEqual(path, f"/api/v4/projects/90893319/repository/files/v0.1.4%2F{name}/raw?ref={COMMIT}&lfs=false")
        metadata = self.pointers[name]
        return ("version https://git-lfs.github.com/spec/v1\noid sha256:{digest}\nsize {size}\n"
                .format(**metadata).encode())

    def publish_archive(self, files=None, *, root=None, sums=None, link=None):
        files = self.new if files is None else files
        windows = os.name == "nt"
        stem = "Crackdown-The-Agency-Edition-0.1.4-" + ("Windows" if windows else "Linux-experimental")
        self.package = stem + (".zip" if windows else ".tar.gz")
        prefix = (root or stem) + "/"
        members = files | {update.SUMS: manifest(files) if sums is None else sums}
        blob = BytesIO()
        if windows:
            with zipfile.ZipFile(blob, "w") as archive:
                for name, data in members.items():
                    entry = zipfile.ZipInfo(prefix + name)
                    if name == link:
                        entry.create_system = 3
                        entry.external_attr = 0o120777 << 16
                    archive.writestr(entry, data, compress_type=zipfile.ZIP_STORED if name == update.SUMS
                                     else zipfile.ZIP_DEFLATED)
        else:
            with tarfile.open(fileobj=blob, mode="w:gz", compresslevel=1) as archive:
                for name, data in members.items():
                    entry = tarfile.TarInfo(prefix + name)
                    entry.mode = 0o755 if name in update.EXECUTABLES else 0o644
                    entry.size = len(data)
                    if name == link:
                        entry.type, entry.linkname = tarfile.SYMTYPE, "target"
                    archive.addfile(entry, BytesIO(data))
        self.archive = blob.getvalue()
        self.available["assets"]["links"] = [asset_link(self.package)]
        self.pointers[self.package] = dict(size=len(self.archive), digest=checksum(self.archive))

    @contextmanager
    def download(self, path, size, span=None):
        if span is None and path == f"{RAW}{self.index_name}?inline=false":
            yield BytesIO(self.index)
        elif span is None:
            self.assertEqual(path, f"{RAW}{self.package}?inline=false")
            self.requests.append(self.package)
            yield BytesIO(self.archive)
        else:
            self.assertEqual(path, f"{RAW}{self.archive_name}?inline=false")
            start, length = span
            self.requests.append((start, length))
            yield BytesIO(self.blob[start:start + length])

    def upgrade(self):
        with patch.object(update, "latest_release", return_value=self.available), \
                patch.object(check_updates, "gitlab", self.pointer), \
                patch.object(update, "download", self.download), redirect_stdout(StringIO()):
            return update.install(self.root, "v0.1.4")

    def assert_installed(self, files):
        self.assertEqual((self.root / self.unchanged).stat().st_mtime, 1609459200)
        self.assertFalse((self.root / self.retired).exists())
        self.assertFalse((self.root / "SHA256SUMS").exists())
        self.assertTrue((self.root / update.PREPARE).is_file())
        self.assertEqual((self.root / update.SUMS).read_bytes(), manifest(files))
        for name, data in self.new.items():
            self.assertEqual((self.root / name).read_bytes(), data, name)
        for name in self.keep:
            self.assertEqual((self.root / name).read_bytes(), b"local data", name)
        if os.name != "nt":
            self.assertEqual((self.root / self.host).stat().st_mode & 0o777, 0o755)
            self.assertTrue(os.access(self.root / self.host, os.X_OK))
        self.assertFalse(list(self.root.glob(".agency-update-*")))

    def test_full_archive_reuses_files_and_preserves_user_data(self):
        self.publish_archive()
        os.utime(self.root / self.unchanged, (1609459200, 1609459200))
        self.assertIn("v0.1.4", self.upgrade())
        self.assertEqual(self.requests, [self.package])
        self.assert_installed(self.new)

    def test_bad_full_archive_never_mutates_installation(self):
        before = self.snapshot()
        for fault in ("digest", "length", "manifest", "identity", "missing", "protected", "traversal",
                      "duplicate", "root", "link"):
            with self.subTest(fault=fault):
                files = dict(self.new)
                if fault == "identity":
                    files[self.release] = identity("0.1.5")
                elif fault == "missing":
                    del files[self.host]
                elif fault == "protected":
                    files["mods/other.txt"] = b"overwrite"
                elif fault == "traversal":
                    files[self.payload + "../other.txt"] = b"overwrite"
                elif fault == "duplicate":
                    files[self.payload + "CHECK_UPDATES.py"] = b"duplicate"
                self.publish_archive(files, root="wrong" if fault == "root" else None,
                                     sums=manifest(files | {self.unchanged: b"wrong"}) if fault == "manifest" else None,
                                     link=self.payload + "incremental.py" if fault == "link" else None)
                if fault == "digest":
                    self.pointers[self.package]["digest"] = "0" * 64
                elif fault == "length":
                    self.pointers[self.package]["size"] += 1
                with self.assertRaises(ValueError):
                    self.upgrade()
                self.assertEqual(self.snapshot(), before)
                self.assertFalse(list(self.root.glob(".agency-update-*")))

    def test_upgrade_reuses_only_matches_and_retires_only_unmodified_package_files(self):
        self.publish_archive()
        self.publish()  # An index takes priority over the full archive.
        if os.name != "nt":
            self.available["assets"]["links"].append(asset_link(self.package))
        # Versions through 0.1.2 kept SHA256SUMS at the top level.
        (self.root / update.SUMS).rename(self.root / "SHA256SUMS")
        missing = self.payload + "setup_backend.py"
        (self.root / missing).unlink()
        os.utime(self.root / self.unchanged, (1609459200, 1609459200))
        self.assertIn("v0.1.4", self.upgrade())
        expected = [(offset, count) for name, _, _, offset, count in self.rows
                    if name == missing or self.new[name] != self.old.get(name)]
        self.assertCountEqual(self.requests, expected)
        self.assert_installed(dict(reversed(self.new.items())))
        with self.assertRaises(ValueError):
            self.upgrade()
        self.assertCountEqual(self.requests, expected)

    def test_document_only_update_does_not_require_preparation(self):
        self.new[self.host] = self.old[self.host]
        self.publish()
        self.upgrade()
        self.assertFalse((self.root / update.PREPARE).exists())

    def test_no_overwrite_of_modified_or_unowned_files(self):
        for name in (self.host, self.payload + "incremental.py"):
            self.put(name, b"local")
            before = self.snapshot()
            with self.assertRaisesRegex(ValueError, "Local changes"):
                self.upgrade()
            self.assertEqual(before, self.snapshot())
            self.assertEqual(self.requests, [])
            self.put(self.host, self.old[self.host])

    def test_broken_index_or_payload_never_mutates_installation(self):
        original = self.snapshot()
        for fault in ("digest", "length", "compressed", "truncated", "wrong release"):
            self.publish()
            if fault == "digest":
                self.pointers[self.index_name]["digest"] = "f"*64
            elif fault == "length":
                self.pointers[self.archive_name]["size"] += 1
            elif fault == "compressed":
                self.blob[self.rows[-2][3]] ^= 0xff
            elif fault == "truncated":
                self.blob.pop()
            else:
                self.available["tag_name"] = "v0.1.5"
            with self.subTest(fault=fault), self.assertRaises((ValueError, zlib.error)):
                self.upgrade()
            self.assertEqual(self.snapshot(), original)
            self.assertFalse(list(self.root.glob(".agency-update-*")))

    def test_index_and_interrupted_range_restart_from_the_same_offset(self):
        tag = self.available["tag_name"]
        base = f"https://github.com/{update.REPO}/releases/download/{tag}/"
        names = self.index_name, self.archive_name
        links = [dict(name=name, state="uploaded", digest="sha256:"+self.pointers[name]["digest"],
                      size=self.pointers[name]["size"], browser_download_url=base+name) for name in names]
        release = dict(self.available, other=dict(tag_name=tag, assets=links))
        requests = []
        @contextmanager
        def interrupted(path, size, span=None):
            requests.append((path, span))
            start, count = span or (0, len(self.index))
            data = self.blob[start:start+count] if span else self.index
            yield BytesIO(data[:max(1, count//2)] if path.startswith(RAW) else data)
        with tempfile.TemporaryDirectory() as tmp, patch.object(check_updates, "gitlab", self.pointer), \
                patch.object(update, "download", interrupted), redirect_stdout(StringIO()):
            archive, files = update.fetch_index(release, tag, update.PLATFORM)
            update.stage_files(Path(tmp), files, [self.host, self.release], archive, update.PLATFORM)
            self.assertEqual((Path(tmp)/"new"/self.host).read_bytes(), self.new[self.host])
            self.assertEqual((Path(tmp)/"new"/self.release).read_bytes(), self.new[self.release])
            self.assertEqual(requests[:2], [(RAW+self.index_name+"?inline=false", None), (base+self.index_name, None)])
            self.assertEqual(requests[2:], [(RAW+self.archive_name+"?inline=false", files[self.host][2:]),
                                            (base+self.archive_name, files[self.host][2:]),
                                            (base+self.archive_name, files[self.release][2:])])

    def test_github_redirect_only_goes_to_an_https_asset_host(self):
        url = f"https://github.com/{update.REPO}/releases/download/v0.1.4/{self.archive_name}"
        for location in ("http://release-assets.githubusercontent.com/a", "https://example.org/a",
                         "https://release-assets.githubusercontent.com.evil.org/a"):
            with patch.object(update, "HTTPSConnection") as connect:
                redirect = connect.return_value.getresponse.return_value
                redirect.status = 302
                redirect.getheader.return_value = location
                with self.assertRaises(ValueError), update.download(url, 256):
                    self.fail("unexpected redirect")
                self.assertEqual(connect.call_count, 1)
        with patch.object(update, "HTTPSConnection") as connect:
            from unittest.mock import Mock
            redirect = Mock(status=302)
            redirect.getheader.return_value = "https://release-assets.githubusercontent.com/blob?key=x"
            connect.return_value.getresponse.side_effect = [redirect, Mock(status=200, length=256)]
            with update.download(url, 256):
                self.assertEqual(connect.call_args.args[0], "release-assets.githubusercontent.com")
                self.assertEqual(connect.return_value.request.call_args.args[:2], ("GET", "/blob?key=x"))

    def test_full_archive_restart_only_for_interruption(self):
        self.publish_archive()
        tag = "v0.1.4"
        github = f"https://github.com/{update.REPO}/releases/download/{tag}/{self.package}"
        lab = f"{RAW}{self.package}?inline=false"
        item = dict(name=self.package, state="uploaded", digest="sha256:"+checksum(self.archive),
                    size=len(self.archive), browser_download_url=github)
        alternate = dict(tag_name=tag, assets=[item])
        seen = []
        @contextmanager
        def interrupted(path, size, span=None):
            seen.append(path)
            yield BytesIO(self.archive[:11] if len(seen) == 1 else self.archive)
        for primary, other, order in ((self.available, alternate, [lab, github]),
                                      (alternate, self.available, [github, lab])):
            seen.clear()
            with tempfile.TemporaryDirectory() as folder, patch.object(check_updates, "gitlab", self.pointer), \
                    patch.object(update, "download", interrupted), redirect_stdout(StringIO()):
                _, size = update.stage_package(Path(folder), dict(primary, other=other), self.package, update.PLATFORM)
                self.assertEqual(size, len(self.archive))
                self.assertEqual(seen, order)
        with patch.object(check_updates, "gitlab", self.pointer), patch.dict(item, digest="sha256:"+"0"*64):
            with self.assertRaisesRegex(ValueError, "Conflicting"):
                update.asset(dict(self.available, other=alternate), self.package)

    def test_rollback_after_files_were_replaced_and_deleted(self):
        original = self.snapshot()
        real = os.replace
        def fail(source, dest):
            if dest == self.root / update.SUMS:
                self.assertEqual((self.root / self.host).read_bytes(), self.new[self.host])
                self.assertFalse((self.root / self.retired).exists())
                raise PermissionError("file locked")
            real(source, dest)
        with patch.object(os, "replace", fail), self.assertRaises(PermissionError):
            self.upgrade()
        self.assertEqual(self.snapshot(), original)
        self.upgrade()

    def test_protected_paths_refused_in_both_inventories(self):
        for name in self.keep[:-2] + ["../file", "support/payload/../../other", "game/hdd7/test",
                "/absolute", "C:/x", "payload/foo:bar", "support/payload/NUL.py", "support/payload/dir./x",
                "game/compiler/../settings.toml", "payload/CON", "support/payload/a\\b", "support/SHA256SUMS"]:
            for platform in ("Linux", "Windows"):
                self.assertFalse(update.package_path(name, platform), (platform, name))
        self.new["mods/other.txt"] = b"destroy"
        self.publish()
        with self.assertRaises(ValueError):
            self.upgrade()
        self.new.pop("mods/other.txt")
        self.publish()
        self.put(update.SUMS, manifest(self.old | {"mods/other.txt": b"local data"}))
        with self.assertRaises(ValueError):
            self.upgrade()
        self.assertEqual(self.requests, [])

    def test_linked_destination_is_never_followed(self):
        name = self.root / self.host
        name.unlink()
        try:
            name.symlink_to(self.root / "settings.toml")
        except OSError as error:
            self.skipTest(str(error))
        with self.assertRaisesRegex(ValueError, "redirected"):
            self.upgrade()
        self.assertEqual((self.root / "settings.toml").read_bytes(), b"local data")

    def test_http_must_serve_only_requested_range_without_redirects(self):
        with patch.object(update, "HTTPSConnection") as connect:
            response = connect.return_value.getresponse.return_value
            response.status, response.length = 200, 100
            with self.assertRaises(ValueError), update.download("/asset", 100, (4, 6)):
                self.fail()
            response.read.assert_not_called()
            response.status = 302
            response.getheader.return_value = "https://example.org/untrusted"
            with self.assertRaises(ValueError), update.download("/asset", 100, (4, 6)):
                self.fail()
            response.status, response.length = 206, 6
            response.getheader.return_value = "bytes 4-9/101"
            with self.assertRaises(ValueError), update.download("/asset", 100, (4, 6)):
                self.fail()
            response.getheader.return_value = "bytes 4-9/100"
            with update.download("/asset", 100, (4, 6)) as result:
                self.assertIs(result, response)
            self.assertEqual(connect.call_args.args, ("gitlab.com",))
            self.assertEqual(connect.return_value.close.call_count, 4)
            self.assertEqual(connect.return_value.request.call_args.kwargs["headers"]["Range"], "bytes=4-9")


if __name__ == "__main__":
    unittest.main()
