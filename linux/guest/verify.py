"""Check the native guest ABI without loading guest code or requiring a host."""
import hashlib
import re
import struct
import sys
from pathlib import Path


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(path, source):
    data = path.read_bytes()
    require(data[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<HH", data, 16) == (3, 62),
            f"{path.name} must be an x86-64 shared object")
    # One sequential read is much faster than seeking for every symbol over WSL's 9p filesystem.
    offset = struct.unpack_from("<Q", data, 40)[0]
    stride, count = struct.unpack_from("<HH", data, 58)
    sections = [struct.unpack_from("<IIQQQQIIQQ", data, offset + i * stride) for i in range(count)]
    symbols, = (s for s in sections if s[1] == 11)  # SHT_DYNSYM
    strings = sections[symbols[6]][4]
    imports = set()
    exports = {}
    for i in range(symbols[4], symbols[4] + symbols[5], symbols[9]):
        name, info, visibility, index, value, size = struct.unpack_from("<IBBHQQ", data, i)
        start = strings + name
        label = data[start:data.index(b"\0", start)].decode()
        if not index:
            imports.add(label)
            continue
        section = sections[index]
        exports[label] = (info, visibility, section[4] + value - section[3], size)

    def contents(label):
        info, visibility, start, size = exports[label]
        require(info == 0x11 and visibility == 0 and size > 0, f"Invalid data export {label}")
        return data[start:start + size]

    mapping = (source / "ppc_func_mapping.cpp").read_text()
    for label, number in re.findall(r"const uint32_t (PPC\w+) = (0x\w+)u;", mapping):
        require(contents(label) == struct.pack("<I", int(number, 16)), f"Mismatch in {label}")
    stamp = re.search(r'const char PPCUpdate\[\] = "([0-9a-f]*)";', mapping)[1]
    require(contents("PPCUpdate") == stamp.encode() + b"\0", "Wrong update stamp")
    for name in ("PPCImports", "PPCBodies", "PPCExactCallees", "PPCSymbols"):
        contents(name)
    names = re.findall(r"\{0x[0-9A-F]+u, ((?:sub|upd)_[0-9A-F]+), __imp__\1\}", mapping)
    require(len(names) > 0 and len(contents("PPCFuncMappings")) == 24 * (len(names) + 1),
            "Wrong guest mapping table length")
    for name in names:
        require(exports[name][:2] == (0x22, 0), f"{name} must be weak with default visibility")
        require(exports["__imp__" + name][:2] == (0x12, 3), f"{name} body must be protected")
    header = (source / "ppc_recomp_shared.h").read_text()
    hooks = re.findall(r"^PPC_HOST_API \w+ (\w+)\(", header, flags=re.MULTILINE)
    missing = [name for name in hooks if f"_Z{len(name)}{name}R10PPCContextPh" not in imports]
    require(len(hooks) == 154 and not missing, f"Unexpected hooks ({len(hooks)}) or missing {missing}")
    require(not any(i.startswith(("__imp__sub_", "__imp__upd_")) for i in imports), "Unresolved guest body")
    entry, = struct.unpack("<I", contents("PPCEntryPoint"))
    print(f"PASS {path.name} entry {entry:08X} update {stamp or 'disc'}, {len(names)} protected bodies,"
          f" {len(hooks)} title hooks, sha256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
