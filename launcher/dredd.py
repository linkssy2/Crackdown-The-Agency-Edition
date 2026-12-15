"""Reconstruct four local overlays from verified retail files and a pinned data-only recipe."""

import hashlib
import json
from pathlib import Path
import zlib


DREDD_INPUTS = {
    "base": (22_190_909, "54a82f04822b2dcc00a386631ef7f7d390d7ac9882ecc54fb9ff1f970c45d925"),
    "stream": (73_625_600, "2104eb506451ea35d9e7c1fce44129ee57fd65c227a203eb188cda7262616e1a"),
    "ffa": (92_962_816, "1764e9e8f3444d601e052d802aa1fce0512a15e2c3a9c2ce4add9f9659082e5d"),
}
DREDD_RESULTS = {
    "base/global.dff": (22_511_172, "4db6c7169c791115ecf4a2d9359508f6277cc0c5975bbf9d4391da47c46ba6e4"),
    "stream/global.resblock": (77_864_960, "e07371c85acad6865f4031476a054b4525bea0ce4e0b3d766da3c49cc354cf07"),
    "roster/Agents.txt": (286, "54a41880eed6492310a70f36746c2728d62d7e59ab61d6fc816ad7e6b1604f14"),
    "roster/Scene.xzp": (464_487, "79af3a81c99e9f33644d07383b0e8bc12d7782fde67b2beebf9c5fe9bd86c383"),
}
_JOB_SIZES = {"agent": 10_309_632, "base": 51_236_617, "agents": 286, "scene": 464_487}


def _read_original(path, name):
    size, digest = DREDD_INPUTS[name]
    with Path(path).open("rb") as file:
        data = file.read(size + 1)
    if len(data) != size or hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Expected an unmodified {Path(path).name}. Verify the game files.")
    return data


def _sources(global_dff, global_resblock, free_pack):
    # Only the exact verified Free-For-All package above uses these STFS extents.
    package = _read_original(free_pack, "ffa")

    def blocks(first, size):
        result = bytearray()
        for block in range(first, first + (size + 4095) // 4096):
            # This STFS layout has one hash table per 170 blocks, plus a parent.
            at = 0xB000 + (block + 1 + block // 170 + (block >= 170)) * 4096
            result.extend(package[at:at + 4096])
        return result[:size]

    data = {
        "agents": blocks(2, 228),
        "scene": blocks(16242, 369_019),
        "meta": zlib.decompress(blocks(918, 10_398)),
        "agent": zlib.decompress(blocks(11783, 8_611_840)[4_477_535:6_563_840]),
    }
    del package
    data["base"] = zlib.decompress(_read_original(global_dff, "base"))
    data["stream"] = _read_original(global_resblock, "stream")
    return data


def _assemble(ops, sources, changes, size):
    def span(data, start, length):
        if type(start) is not int or start < 0 or start + length > len(data):
            raise ValueError("Invalid range in the Agent 13 recipe.")
        return data[start:start + length]

    if not isinstance(ops, list) or len(ops) > 50_000:
        raise ValueError("Invalid operation count in the Agent 13 recipe.")
    out = bytearray()
    for op in ops:
        if not isinstance(op, list) or not op:
            raise ValueError("Invalid Agent 13 operation.")
        tag, *args = op
        if tag == "zero" and len(args) == 1:
            length, = args
        elif tag == "add" and len(args) == 2:
            offset, length = args
        elif (tag == "copy" and len(args) == 3) or (tag == "xor" and len(args) == 4):
            source, offset, length = args[:3]
            if not isinstance(source, str) or source not in sources:
                raise ValueError("Unknown source in the Agent 13 recipe.")
        else:
            raise ValueError("Unknown operation in the Agent 13 recipe.")
        if type(length) is not int or length <= 0 or len(out) + length > size:
            raise ValueError("Invalid output length in the Agent 13 recipe.")
        if tag == "zero":
            out.extend(bytes(length))
        elif tag == "add":
            out.extend(span(changes, offset, length))
        else:
            piece = span(sources[source], offset, length)
            if tag == "xor":
                delta = span(changes, args[3], length)
                value = int.from_bytes(piece, "little") ^ int.from_bytes(delta, "little")
                piece = value.to_bytes(length, "little")
            out.extend(piece)
    if len(out) != size:
        raise ValueError("Incomplete Agent 13 recipe.")
    return bytes(out)


def rebuild(recipe: bytes, changes: bytes, global_dff: Path, global_resblock: Path,
            free_pack: Path) -> dict[str, bytes]:
    """Call only after verifying the fixed mod archive digest and limiting ZIP entry sizes."""
    spec = json.loads(recipe)
    if (not isinstance(spec, dict) or spec.get("version") != 1
            or not isinstance(spec.get("jobs"), dict) or spec["jobs"].keys() != _JOB_SIZES.keys()):
        raise ValueError("Unsupported Agent 13 recipe.")
    sources = _sources(global_dff, global_resblock, free_pack)

    def job(name):
        return _assemble(spec["jobs"][name], sources, changes, _JOB_SIZES[name])

    agent = zlib.compress(job("agent"), 6)
    if len(agent) != 4_237_560:
        raise ValueError("The mod needs a compatible zlib compressor. Check your Python runtime.")
    results = {
        "base/global.dff": zlib.compress(job("base"), 4),
        "stream/global.resblock": sources["stream"] + bytes(-len(agent) % 2048) + agent,
        "roster/Agents.txt": job("agents"),
        "roster/Scene.xzp": job("scene"),
    }
    for name, (size, digest) in DREDD_RESULTS.items():
        if len(results[name]) != size or hashlib.sha256(results[name]).hexdigest() != digest:
            raise ValueError(f"Rebuilt {name} failed verification.")
    return results
