"""Build the TU6 module locally. No translated guest code is packaged."""
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from game_files import PACKS

WINDOWS = os.name == "nt"
MODULE = "Crackdown.update.dll" if WINDOWS else "Crackdown.update.so"
HOST = "Crackdown.exe" if WINDOWS else "Crackdown"
UPDATE = "e50e6ae5019b7b5bbf9a17837d3c814f8defae22"


def digest(file):
    sha = hashlib.sha256()
    with file.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            sha.update(block)
    return sha.hexdigest()


def guest_identity(game, previous, *, runtime=None):
    """Return the previous object only when its host, recipe, header and module still match."""
    runtime = runtime or game
    kit = runtime / "compiler"
    host = runtime / HOST
    module = game / MODULE
    vmx = kit / "include/cpu/ppc_vmx.h"
    for path in (kit, host, module, vmx):
        if path.resolve() != path.absolute():
            raise ValueError(f"Refusing a redirected path at {path}")
    identity = {"host": digest(host), "recipe": digest(Path(__file__)), "vmx": digest(vmx)}
    if (isinstance(previous, dict) and all(previous.get(k) == v for k, v in identity.items())
            and module.is_file() and (not WINDOWS or module.stat().st_mtime_ns > host.stat().st_mtime_ns)
            and previous.get("module") == digest(module)):
        return previous
    return identity


def build_guest(assets, game, say, previous, log=None, *, runtime=None):
    """Return the identity of a complete build, retaining the old module on failure."""
    identity = guest_identity(game, previous, runtime=runtime)
    if identity is previous:
        return previous
    kit = (runtime or game) / "compiler"
    module = game / MODULE
    with tempfile.TemporaryDirectory(prefix=".compile-", dir=game) as workdir:
        work = Path(workdir)
        def run(label, command):
            result = subprocess.run(command, cwd=work, stdin=subprocess.DEVNULL,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0)
            text = result.stdout.decode("utf-8", "replace")
            if log and text:
                print(text, file=log, flush=True)
            if result.returncode:
                detail = next((s for s in text.splitlines() if "error:" in s), text.strip()[-350:])
                raise ValueError(f"{label} failed ({result.returncode}). {detail}")

        say("progress 0.960 Translating Title Update 6 with XEXRecomp")
        run("Translation", [kit / ("xex_recomp.exe" if WINDOWS else "xex_recomp"),
                            kit / "config/game.toml", assets / "default.xex", work,
                            "--update", assets / PACKS[1][1]])
        mapping = (work / "ppc_func_mapping.cpp").read_bytes()
        if (b"PPCEntryPoint = 0x827CF278u;" not in mapping or
                f'PPCUpdate[] = "{UPDATE}";'.encode() not in mapping):
            raise ValueError("Translation did not produce the required Title Update 6 module.")

        inc = kit / "include"
        flags = ["-std=c++20", "-O2", "-march=x86-64-v2", "-ffp-contract=off", "-fno-math-errno",
                 "-fno-strict-aliasing", "-DNDEBUG", "-w", "-nostdinc", "-nostdinc++",
                 "-isystem", inc / "freestanding", "-I", inc]
        if WINDOWS:
            cc = kit / "clang.exe"
            flags += ["-target", "x86_64-pc-windows-msvc", "-fms-compatibility-version=19.40",
                      "-DPPC_GAME_CODE", "-mno-stack-arg-probe", "-mllvm", "-inline-threshold=500"]
            link = [kit / "lld-link.exe", "/dll", "/noentry", "/nodefaultlib", "/machine:x64",
                    "/opt:noicf", "/def:exports.def", "/implib:code.lib", "/out:" + MODULE, kit / "Crackdown.lib"]
        else:
            cc = kit / "clang++"
            flags += ["-fPIC", "-fno-exceptions", "-fno-rtti"]
            link = [kit / "ld.lld", "-shared", "-o", MODULE]
        parts = ["ppc_func_mapping"] + [f"ppc_recomp.{n}" for n in range(128)]
        header = '#include "ppc_recomp_shared.h"\n'
        if not WINDOWS:
            header = '#include "exports.h"\n' + header
        (work / "build.h").write_text(header, encoding="ascii")
        run("Compiler setup", [cc, *flags, "-x", "c++-header", "build.h", "-o", "build.pch"])

        def compile_one(unit):
            run("Compilation", [cc, *flags, "-include-pch", "build.pch",
                                "-c", unit + ".cpp", "-o", unit + ".obj"])

        with ThreadPoolExecutor(max_workers=min(6, os.cpu_count() or 1)) as pool:
            tasks = [pool.submit(compile_one, unit) for unit in parts]
            try:
                for index, task in enumerate(as_completed(tasks), 1):
                    task.result()
                    say(f"progress {0.965 + 0.03 * index / len(parts):.4f} Compiling {index} of {len(parts)}")
            except BaseException:
                for task in tasks:
                    task.cancel()
                raise
        say("progress 0.998 Linking the game")
        run("Linking", link + [unit + ".obj" for unit in parts])
        built = work / MODULE
        identity["module"] = digest(built)
        built.replace(module)
    return identity
