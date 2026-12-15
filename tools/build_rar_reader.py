"""Build the portable RAR reader from the reviewed libarchive source archive."""
from hashlib import sha256
import os
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / ".deps/libarchive-3.8.11"
SHA256 = "a3dc0872b1b39da34dc18ef1b944f0f11ffd37425d70ae04be679279f1cf43d2"
DISABLED = ("OPENSSL MD LIBB2 LZ4 LZMA ZSTD ZLIB BZip2 LIBXML2 BSDXML EXPAT WIN32_XMLLITE "
            "PCREPOSIX PCRE2POSIX CNG TAR CPIO CAT UNZIP XATTR ACL TEST INSTALL WERROR")


def build():
    archive = SOURCE.parent / (SOURCE.name + ".tar.xz")
    if sha256(archive.read_bytes()).hexdigest() != SHA256:
        raise ValueError(f"Unexpected libarchive source at {archive}")
    if not SOURCE.exists():
        subprocess.run(["cmake", "-E", "tar", "xJf", archive], cwd=SOURCE.parent, check=True)
    windows = os.name == "nt"
    output = ROOT / "out/build" / ("rar-windows" if windows else "rar-linux")
    options = ["-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=ON"]
    options += [f"-DENABLE_{name}=OFF" for name in DISABLED.split()]
    if windows:
        options += ["-G", "Visual Studio 17 2022", "-A", "x64", "-DMSVC_USE_STATIC_CRT=ON"]
    else:
        options += ["-DENABLE_LIBGCC=OFF"]
    subprocess.run(["cmake", "-S", SOURCE, "-B", output, *options], check=True)
    subprocess.run(["cmake", "--build", output, "--config", "Release", "--parallel", "8",
                    "--target", "archive"], check=True)


if __name__ == "__main__":
    build()
