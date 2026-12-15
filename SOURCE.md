# Crackdown: The Agency Edition 0.1.2 · Source

This branch includes the reviewed 0.1.2 source for the [PC project](https://github.com/linkssy2/Crackdown-The-Agency-Edition). For a playable installation, use a [platform package](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases) and your own game files. See [installation](docs/RECOMPLAUNCHER.md), [controls](CONTROLS.md) and [credits](docs/CREDITS.md).

## What is here

| Directory | Purpose |
| --- | --- |
| `src/`, `config/` | Crackdown host code and title-specific XEXRecomp configuration |
| `sdk/` | Reviewed XEXRecomp runtime, translator and build files with local changes |
| `launcher/` | Windows launcher, shared install logic and GitHub release checker |
| `linux/` | Native Vulkan port, platform code and GTK launcher |
| `tools/` | Import and menu preparation, build helpers, packaging and selected tests |
| `resources/hd-ui/`, `third_party/` | Project interface materials and the RexLiveless integration |

The source tree excludes original game files, the title icon, translated guest code, generated modules, development build directories, saves, private tests and captures. The Windows and Linux packages build the title module from the player’s verified inputs. The source snapshot requires a prepared development environment. A complete rebuild of the published packages from this snapshot alone has not been verified.

## Updating to 0.1.2

Rebuild the TU6 module using the updated `sdk/runtime/cpu/ppc_vmx.h`. It corrects the conversion of wave data to half precision. The host keeps the wave grid at 128×128 across render scales. Changing the host alone leaves the old conversion in an existing module.

The packaged launchers require one setup pass for this version. Setup includes the VMX header hash in the build identity and writes `assets/.crackdown-ready-v3.json` after a successful build. Existing disc files can be reused. Leave any earlier readiness file in place and let setup create the new one.

## Developer setup

1. Start with [TGP482’s Xbox360XEXRecomp at 7fb6bdcf](https://github.com/TGP482/Xbox360XEXRecomp/tree/7fb6bdcfbfb565ad6cb2b32502490a24165710a4) as the base for `sdk/`, then overlay the SDK files from this archive. Preserve local changes from this snapshot. The unmodified upstream file `runtime/xex/xex.cpp` is omitted here. Its Git blob at that revision is `bb47cc3c44a732d12c55292acb3f7056689e4f17`.
2. Use your own verified disc and raw packages. Development tools expect the full extracted disc under `assets/`, including `assets/default.xex`. Place the TU6 file under `assets/title-update/596F9615/` and both packs under `assets/dlc-packages/4D5307DC/00000002/`. See `launcher/game_files.py` for the pins. Keep a backup of your inputs and keep generated game files private.
3. Create the `out/launcher/` directory. Generate the disc inventory from the original ISO with `python -B -m launcher.disc_import "path/to/Crackdown.iso" out/launcher/disc-manifest.json`. The importer verifies the expected digest. Run `python -B tools/prepare_launcher_icon.py` for the original 64×64 thumbnail from Free-For-All.
4. On Windows use x64 Visual Studio C++ tools with LLVM, CMake 3.25+, Ninja, the Windows SDK, .NET Framework 4.8 and Python 3.12. The release preset targets x86-64-v2. Review `sdk/cmake/XexRecomp.cmake` for dependency versions. Start with `tools\build_native.cmd --target Crackdown` for the development host and `./tools/build_launcher.ps1 -StageDirectory out/launcher/portable` for the launcher. Use a fresh development directory. The original release staging process used private build records and a separate Windows icon resource step.
5. The Linux build uses Clang and LLD 22, CMake, Ninja, the native libraries in [the Linux guide](linux/README.md), OpenSSL, libpng and FAudio development headers. Review `linux/CMakeLists.txt` and `linux/guest.cmake` for the prepared source paths. Supply DXC 1.8.2505.1 and vkd3d-proton 3.0.1 headers under `.deps/native-linux/`. Run `bash linux/build_ffmpeg.sh /path/to/ffmpeg-8.1.3.tar.xz`. The Linux scripts expect the local disc translation, TU6 guest parts, generated UI includes and dependency trees to exist before `bash tools/build_linux.sh`.

The exported packaging scripts look in `.deps/python-3.12.13/` for the Windows Python runtime, `.deps/dxc-1.8.2505.1/` for the Windows DXC notices and `.deps/llvm-linux/` for the Linux compiler, libraries and notices. The Windows packager expects `out/build/release/Crackdown.exe` and `out/build/release/compiler/Crackdown.lib`. Packaging also requires compatible toolchains, runtime libraries and their notices. Inspect the input checks in the packaging scripts before building. Keep all SDK, Guide, XUI and dependency notices with the corresponding code.

## Offline checks

Run from the extracted source root with Python 3.10 or newer. These use synthetic inputs.

```sh
python -B tools/test_disc_import.py
python -B tools/test_recomplauncher.py
python -B tools/test_check_updates.py
```

On Linux, `python3 -B linux/test_launcher.py` checks the launcher with temporary files. With GTK 3 and a desktop session, `python3 -B linux/test_frontend.py` checks focus, controls and layout in an offscreen window.

Each component retains its own terms. See [credits and notices](docs/CREDITS.md).
