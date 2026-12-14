"""Ship only the local overlay recipes and the XUI tooling license."""
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
RECIPES = {
    TOOLS / "build_native_options.py": "write_file",
    TOOLS / "build_tu6_options.py": "main",
    TOOLS / "prepare_traffic_lod.py": "main",
    TOOLS / "xui_format/xzp.py": "output_root",
    TOOLS / "xui_format/xur.py": "dump",
}


def overlay_files():
    yield "overlays.py", TOOLS.parent / "launcher/overlays.py"
    for path in RECIPES:
        yield path.relative_to(TOOLS).as_posix(), path
    yield "native_menu_sources.json", TOOLS / "native_menu_sources.json"
    for name in ("__init__.py", "edit.py", "schema.py", "xus.py", "LICENSE"):
        yield "xui_format/" + name, TOOLS / "xui_format" / name


def recipe_bytes(file):
    if file not in RECIPES:
        return None
    code, boundary, _ = file.read_text(encoding="utf-8").partition("\ndef " + RECIPES[file] + "(")
    if not boundary:
        raise ValueError(f"Review setup recipe after changes to {file.name}")
    omit = {"import argparse", "import sys", "import tempfile", "import os", "sys.dont_write_bytecode = True"}
    if file.name != "build_native_options.py":
        omit.add("import json")
    if file.name in ("build_tu6_options.py", "prepare_traffic_lod.py"):
        omit.add("from pathlib import Path")
    lines = [line for line in code.splitlines() if line not in omit and not line.startswith("OUTPUT = ")]
    return ("\n".join(lines).rstrip() + "\n").encode()
