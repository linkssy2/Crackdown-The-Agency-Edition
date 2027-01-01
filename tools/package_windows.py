"""Build the Windows launcher ZIP from reviewed runtime files."""
import argparse
import hashlib
from pathlib import Path
import zipfile

from package_linux import CHECKSUMS, ROOT, compiler_inputs, package_stream, payload, shared_notices


BUILD = ROOT / "out/build/release"
PROGRAMS = Path("C:/Program Files (x86)")
CRT = PROGRAMS / "Microsoft Visual Studio/2022/BuildTools/VC/Redist/MSVC/14.44.35112/x64/Microsoft.VC143.CRT"
SDK = PROGRAMS / "Windows Kits/10/Licenses/10.0.26100.0"
PYTHON = ROOT / ".deps/python-3.12.13"


def python_files():
    # Pin the complete list of names and bytes, including the isolated search path.
    # Only the standard library and setup's native modules are needed.
    names = ("LICENSE.txt", "python.exe", "python3.dll", "python312.dll", "python312._pth",
             "vcruntime140.dll", "vcruntime140_1.dll", "DLLs/_bz2.pyd", "DLLs/_ctypes.pyd",
             "DLLs/_hashlib.pyd", "DLLs/_lzma.pyd", "DLLs/libcrypto-3-x64.dll", "DLLs/libffi-8.dll",
             "DLLs/unicodedata.pyd", "DLLs/_socket.pyd", "DLLs/_ssl.pyd", "DLLs/libssl-3-x64.dll", "DLLs/select.pyd")
    library = [f.relative_to(PYTHON).as_posix() for f in (PYTHON / "Lib").rglob("*.py")]
    entries = sorted((*names, *library))
    digest = hashlib.sha256()
    for name in entries:
        digest.update(name.encode() + b"\0" + hashlib.sha256((PYTHON / name).read_bytes()).digest())
    if digest.hexdigest() != "350b61f6e8b990e1e901f16828be2afb1d1e71c04ee2585bb70120b14720b24a":
        raise ValueError("Review the embedded Python 3.12.13 runtime before packaging.")
    # Keep the upstream runtime pin intact, but omit unused demos, debuggers and optional services.
    unused = ("Lib/__phello__/", "Lib/asyncio/", "Lib/curses/", "Lib/dbm/", "Lib/multiprocessing/",
              "Lib/sqlite3/", "Lib/wsgiref/", "Lib/xmlrpc/", "Lib/zoneinfo/")
    for name in entries:
        if not name.startswith(unused) and name not in {
                "Lib/__hello__.py", "Lib/pdb.py", "Lib/bdb.py", "Lib/pickletools.py", "Lib/profile.py",
                "Lib/cProfile.py", "Lib/pstats.py", "Lib/trace.py", "Lib/tracemalloc.py",
                "Lib/imaplib.py", "Lib/poplib.py", "Lib/mailbox.py", "Lib/smtplib.py", "Lib/http/server.py"}:
            yield "support/payload/python/" + name, PYTHON / name


def notices():
    for name in ("LICENSE", "THIRD_PARTY.txt"):
        yield "XEXRecomp/" + name, ROOT / "sdk" / name
    yield from shared_notices()
    for name in ("LICENSE-LLVM.txt", "LICENSE-MIT.txt", "LICENSE-MS.txt"):
        yield "DXC/" + name, ROOT / ".deps/dxc-1.8.2505.1" / name
    for name in ("sdk_license.rtf", "sdk_third_party_notices.rtf"):
        yield "Windows-SDK/" + name, SDK / name
    yield "FFmpeg-LICENSE.txt", BUILD / "FFmpeg-LICENSE.txt"


def inputs():
    yield from payload(windows=True)
    for app in ("Crackdown Launcher.exe", "Play Crackdown.exe"):
        yield app, ROOT / "out/launcher/portable" / app
    yield "game/Crackdown.exe", BUILD / "Crackdown.exe"
    for name in ("avcodec-62.dll", "avutil-60.dll",
                 "swresample-6.dll", "dxcompiler.dll", "dxil.dll"):
        yield "game/" + name, BUILD / name
    for name in ("msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        yield "game/" + name, CRT / name
    for rel, file in compiler_inputs():
        yield "game/" + rel, file
    for name in ("xex_recomp.exe", "clang.exe", "lld-link.exe", "LLVM-LICENSE.txt"):
        yield "game/compiler/" + name, BUILD / "compiler" / name
    yield "game/compiler/Crackdown.lib", BUILD / "compiler/Crackdown.lib"
    for name in ("cstdint", "cstring", "cmath", "csetjmp", "limits", "type_traits"):
        yield "game/compiler/include/freestanding/" + name, BUILD / "compiler/include/freestanding" / name
    for name in ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        yield "game/compiler/" + name, CRT / name
    for name, file in notices():
        yield "support/licenses/" + name, file
    yield from python_files()


def checked_inputs():
    seen = {"sha256sums", CHECKSUMS.casefold()}
    for name, file in inputs():
        if (name.casefold() in seen or ":" in name or "\\" in name or
                any(part in ("", ".", "..") for part in name.split("/"))):
            raise ValueError(f"Duplicate or unsafe ZIP path {name}")
        seen.add(name.casefold())
        if not file.is_file() or file.resolve(strict=True) != file.absolute():
            raise ValueError(f"Missing or redirected input {file}")
        with package_stream(name, file) as stream:
            header = stream.read(2)
        if name == "Play Crackdown.exe":
            # Older shortcuts silently open the GUI and report success for manager commands.
            shortcut = file.read_bytes()
            if b"RecompStart" not in shortcut or b"RunRecomp" not in shortcut:
                raise ValueError("Rebuild Play Crackdown.exe with tools/build_launcher.ps1 -StageDirectory out/launcher/portable")
        if name.endswith((".exe", ".dll", ".pyd")) and header != b"MZ":
            raise ValueError(f"Expected a Windows binary at {file}")
        # Some standard-library package initializers are empty by design.
        if not header and not name.startswith("support/payload/python/Lib/"):
            raise ValueError(f"Unexpected empty input {file}")
        yield name, file


def package(output):
    if output.suffix.lower() != ".zip" or output.stem in (".", ".."):
        raise ValueError("Choose a named .zip file.")
    files = list(checked_inputs())
    prefix = output.stem + "/"
    output.parent.mkdir(parents=True, exist_ok=True)
    target = output.open("xb")
    try:
        with target, zipfile.ZipFile(target, "w") as archive:
            lines = []
            for name, file in files:
                entry = zipfile.ZipInfo(prefix + name, (2021, 1, 1, 0, 0, 0))
                entry.compress_type = zipfile.ZIP_DEFLATED
                digest = hashlib.sha256()
                with archive.open(entry, "w") as dest, package_stream(name, file) as source:
                    for chunk in iter(lambda: source.read(1 << 20), b""):
                        digest.update(chunk)
                        dest.write(chunk)
                lines.append(f"{digest.hexdigest()}  {name}\n")
            archive.writestr(zipfile.ZipInfo(prefix + CHECKSUMS), "".join(lines))
    except BaseException:
        output.unlink()
        raise
    print(f"Windows ZIP {output} with {len(files)} inputs, {output.stat().st_size:,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "out/release/Crackdown-Windows.zip")
    parser.add_argument("--check", action="store_true", help="Check all inputs without creating a ZIP.")
    args = parser.parse_args()
    try:
        if args.check:
            print(f"Verified {len(list(checked_inputs()))} Windows package inputs")
        else:
            package(args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
