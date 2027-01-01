# Crackdown: The Agency Edition 0.1.10 · Source

This branch includes the reviewed 0.1.10 source for the [PC project](https://github.com/linkssy2/Crackdown-The-Agency-Edition). For a playable installation, use a platform package from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10) and your own game files. See [installation](docs/RECOMPLAUNCHER.md), [controls](CONTROLS.md) and [credits](docs/CREDITS.md).

## What is here

| Directory | Purpose |
| --- | --- |
| `src/`, `config/` | Crackdown host code and title-specific XEXRecomp configuration |
| `sdk/` | Reviewed XEXRecomp runtime, translator and build files with local changes |
| `launcher/` | Windows launcher, shared setup logic, optional mod installer and GitHub and GitLab release checker |
| `linux/` | Native Vulkan port, platform code and GTK launcher |
| `tools/` | Import and menu preparation, build helpers, packaging and selected tests |
| `resources/hd-ui/`, `third_party/` | Project interface materials and the RexLiveless integration |

The source tree excludes original game files, the title icon, translated guest code, generated modules, development build directories, saves, private tests and captures. The Windows and Linux packages build the title module from the player’s verified inputs. The source snapshot requires a prepared development environment. A complete rebuild of the published packages from this snapshot alone has not been verified.

## Changes in 0.1.10

The ledge attachment hook scales the step count and displacement together using the measured frame time. It preserves the original approach at 30 FPS. Regenerate the base and TU6 translations with the matching configuration and rebuild the host and game module together.

Players can prepare the game with the disc and TU6 alone. The standalone launcher verifies each optional add-on independently. RecompLauncher preserves installed packs when the file selections are blank. The optional Judge Dredd appearance uses the same Agent 11 model from either verified pack. Its GitLab 0.1.9 download and SHA-256 remain pinned in `launcher/mods.py`.

## Updating to 0.1.10

Back up saves, settings and mods first. On Windows use **Settings → Check for updates → Install**. On native Linux replace the AppImage and keep the data directory. If moving from Linux 0.1.7, use the [manual migration guide](docs/RECOMPLAUNCHER.md#moving-from-linux-017). For managed installations, update through RecompLauncher and run Easy Setup.

Standalone setup rebuilds the module with the matching compiler. Keep `assets/.crackdown-ready-v3.json` and any imported `assets/.installed/` files. The Windows updater verifies the package and preserves matching files. If the other host offers the same version, filename, size and SHA-256, the updater can retry a failed download there.

## Developer setup

1. Start with [TGP482’s Xbox360XEXRecomp at 7fb6bdcf](https://github.com/TGP482/Xbox360XEXRecomp/tree/7fb6bdcfbfb565ad6cb2b32502490a24165710a4) as the base for `sdk/`, then overlay the SDK files from this archive. Preserve local changes from this snapshot. The unmodified upstream file `runtime/xex/xex.cpp` is omitted here. Its Git blob at that revision is `bb47cc3c44a732d12c55292acb3f7056689e4f17`.
2. Use your own verified disc and raw packages. Development tools expect the full extracted disc under `assets/`, including `assets/default.xex`. Place the TU6 file under `assets/title-update/596F9615/` and any packs used for development under `assets/dlc-packages/4D5307DC/00000002/`. See `launcher/game_files.py` for the pins. Keep a backup of your inputs and keep generated game files private.
3. Create the `out/launcher/` directory. Generate the disc inventory from the original ISO with `python -B -m launcher.disc_import "path/to/Crackdown.iso" out/launcher/disc-manifest.json`. The importer verifies the expected digest. Run `python -B tools/prepare_launcher_icon.py` for the original 64×64 thumbnail from Free-For-All. This development step needs that pack even though players can use the packaged launcher without it.
4. On Windows use x64 Visual Studio C++ tools with LLVM, CMake 3.25+, Ninja, the Windows SDK, .NET Framework 4.8 and Python 3.12. The release preset targets x86-64-v2. Review `sdk/cmake/XexRecomp.cmake` for dependency versions. Start with `tools\build_native.cmd --target Crackdown` for the development host and `./tools/build_launcher.ps1 -StageDirectory out/launcher/portable` for the launcher. Use a fresh development directory. The original release staging process used private build records and a separate Windows icon resource step.
5. The Linux build uses Clang and LLD 22, CMake, Ninja, the native libraries in [the Linux guide](linux/README.md), OpenSSL, libpng and FAudio development headers. Review `linux/CMakeLists.txt` and `linux/guest.cmake` for the prepared source paths. Supply DXC 1.8.2505.1 and vkd3d-proton 3.0.1 headers under `.deps/native-linux/`. Run `bash linux/build_ffmpeg.sh /path/to/ffmpeg-8.1.3.tar.xz`. The Linux scripts expect the disc translation under `generated/game/`, TU6 parts under `generated/tu6/`, generated UI includes and dependency trees to exist before `bash tools/build_linux.sh`.

The exported packaging scripts look in `.deps/python-3.12.13/` for the Windows Python runtime, `.deps/dxc-1.8.2505.1/` for the Windows DXC notices and `.deps/llvm-linux/` for the Linux compiler, libraries and notices. The Windows packager expects `out/build/release/Crackdown.exe` and `out/build/release/compiler/Crackdown.lib`. Packaging also requires compatible toolchains, runtime libraries and their notices. Inspect the input checks in the packaging scripts before building. Keep all SDK, Guide, XUI and dependency notices with the corresponding code.

### Linux exports

Use matching XEXRecomp output for the host and guest modules. The host exports the title hooks with `-rdynamic`. The guest uses `linux/guest/exports.h` to keep the original function bodies local while allowing host overrides. The Linux build runs `linux/guest/verify.py` on both modules to check their exports and required hooks. To change the host source or staging directory, set the CMake cache paths `CRACKDOWN_HOST_SOURCE` or `CRACKDOWN_HOST_OUTPUT`.

## Offline checks

Use Python 3.11 or later from the extracted source root. Python 3.12 matches the Windows toolchain. To run the setup tests, place the libarchive 3.8.11 source archive at `.deps/libarchive-3.8.11.tar.xz` first. The build helper checks its SHA-256, extracts the RAR test fixture and compiles the reader with CMake. On Windows it requires Visual Studio 2022 with x64 C++ tools.

```sh
python -B tools/build_rar_reader.py
python -B tools/test_disc_import.py
python -B tools/test_recomplauncher.py
python -B tools/test_optional_dlc.py
python -B tools/test_incremental.py
python -B tools/test_check_updates.py
python -B tools/test_mods.py
```

On Linux, `python3 -B linux/test_launcher.py` checks the launcher with temporary files. With GTK 3 and a desktop session, `python3 -B linux/test_frontend.py` checks focus, controls and layout in an offscreen window.

Each component retains its own terms. See [credits and notices](docs/CREDITS.md).
