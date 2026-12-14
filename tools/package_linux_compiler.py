"""Stage only the verified LLVM tools for local native x86-64 guest compilation."""
from pathlib import Path
import hashlib

ROOT = Path(__file__).resolve().parents[1]
LLVM = ROOT / ".deps/llvm-linux"
# Non-system dependencies of clang++ and ld.lld in this LLVM 22.1.8 build.
LIBS = (
    "libclang-cpp.so.22.1", "libLLVM.so.22.1", "libffi.so.8", "libedit.so.2",
    "libz3.so.4", "libz.so.1", "libzstd.so.1", "libxml2.so.2", "libtinfo.so.6",
    "libbsd.so.0", "libicuuc.so.70", "liblzma.so.5", "libmd.so.0", "libicudata.so.70",
)
PACKAGES = (
    "clang-22", "lld-22", "libclang-cpp22", "libllvm22", "libffi8", "libedit2",
    "libz3-4", "zlib1g", "libzstd1", "libxml2", "libtinfo6", "libbsd0", "libicu70",
    "liblzma5", "libmd0",
)


def _compiler_files():
    names = ["compiler/clang++", "compiler/ld.lld"]
    names.extend("lib/" + lib for lib in LIBS)
    names.extend(f"licenses/native/{pkg}.copyright" for pkg in PACKAGES)
    digest = hashlib.sha256()
    for name in names:
        path = LLVM / name
        if not path.is_file() or path.resolve() != path:
            raise ValueError(f"Missing or redirected Linux compiler dependency {name}")
        digest.update(name.encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
    if digest.hexdigest() != "b23a7e70b0f66081f837f4aca20ad4102d1734534139bda6b8b415bf0fcd39eb":
        raise ValueError("Review the Linux LLVM toolchain and license files before packaging.")
    return names


def linux_toolchain():
    for name in _compiler_files():
        yield name, LLVM / name
    for name in ("cmath", "csetjmp", "cstdint", "cstring", "limits"):
        base = "linux/guest" if name == "csetjmp" else "sdk/runtime/cpu"
        yield "compiler/include/freestanding/" + name, ROOT / base / "freestanding" / name
