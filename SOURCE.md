# Crackdown: The Agency Edition 0.1.8 · Source

This branch includes the reviewed 0.1.8 source for the [PC project](https://github.com/linkssy2/Crackdown-The-Agency-Edition). For a playable installation, use a [platform package](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases) and your own game files. See [installation](docs/RECOMPLAUNCHER.md), [controls](CONTROLS.md) and [credits](docs/CREDITS.md).

## What is here

| Directory | Purpose |
| --- | --- |
| `src/`, `config/` | Crackdown host code and title-specific XEXRecomp configuration |
| `sdk/` | Reviewed XEXRecomp runtime, translator and build files with local changes |
| `launcher/` | Windows launcher, shared setup logic, optional mod installer and GitHub release checker |
| `linux/` | Native Vulkan port, platform code and GTK launcher |
| `tools/` | Import and menu preparation, build helpers, packaging and selected tests |
| `resources/hd-ui/`, `third_party/` | Project interface materials and the RexLiveless integration |

The source tree excludes original game files, the title icon, translated guest code, generated modules, development build directories, saves, private tests and captures. The Windows and Linux packages build the title module from the player’s verified inputs. The source snapshot requires a prepared development environment. A complete rebuild of the published packages from this snapshot alone has not been verified.

## Changes in 0.1.8

Vulkan prepares more shader pipelines at startup, reuses matching samplers and reduces repeated work on world geometry, shader constants and shadows. These changes target frame pacing during city traversal and district briefings. Draw distance, lighting and shadow settings are unchanged.

On a Steam Deck using its 1280×800 display in widescreen mode, native Vulkan now uses the 1280×720 game area as the basis for render scaling. At 100% this avoids rendering extra pixels that would be scaled down for the display.

The Controls menu adds right-stick sensitivity and separate left and right stick dead zones. Existing input behavior remains the default. Graphics page 5 adds optional HDR output. It expands the original SDR image for scRGB on Direct3D and HDR10 on Vulkan, with SDR fallback. Apply and restart to change HDR.

At high frame rates, the movement check could mistake a short step near the top of a jump for standing still. The check now accounts for frame time so the agent can land normally after jumping against a wall.

Campaign performance was measured on Windows Vulkan. Steam Deck performance and physical HDR displays remain unverified.

## Updating to 0.1.8

RecompLauncher uses one profile for Windows and native Linux. It keeps game files, saves, settings and caches in its managed data directory. Back up your four save entries before upgrading and restore them after setup.

On standalone Windows choose **Settings → Check for updates → Install** in the 0.1.7, 0.1.6 or refreshed 0.1.5 launcher when the update is available. On Linux, 0.1.8 ships as an AppImage. Follow the [manual Linux migration guide](docs/RECOMPLAUNCHER.md#moving-from-linux-017) to retain existing data.

Rebuild the Title Update 6 module with the matching host and XEXRecomp files. The launcher uses the host, build script and `sdk/runtime/cpu/ppc_vmx.h` hashes to check whether a previous module can be reused. Setup also regenerates menu files.

Run setup once after updating. A successful setup writes `assets/.crackdown-ready-v3.json`. Keep it and any imported `assets/.installed/` files in place. For future releases the standalone Windows updater accepts a platform archive with a GitHub SHA-256 digest. When a separate update index is present, it can fetch only the changed files.

The former `distant_lod` setting seeds any missing `distant_terrain`, `distant_cars` and `distant_npcs` entries. Extended preserves the original car and pedestrian models. Max carries across all three. Applying graphics settings saves the individual choices.

The Windows and native Linux launchers fetch the original Judge Dredd package from v0.1.3. The archive tag and SHA-256 are pinned together in `launcher/mods.py`. The launcher verifies the download and builds the appearance from your installed files. Keep generated mod files private.

## Developer setup

1. Start with [TGP482’s Xbox360XEXRecomp at 7fb6bdcf](https://github.com/TGP482/Xbox360XEXRecomp/tree/7fb6bdcfbfb565ad6cb2b32502490a24165710a4) as the base for `sdk/`, then overlay the SDK files from this archive. Preserve local changes from this snapshot. The unmodified upstream file `runtime/xex/xex.cpp` is omitted here. Its Git blob at that revision is `bb47cc3c44a732d12c55292acb3f7056689e4f17`.
2. Use your own verified disc and raw packages. Development tools expect the full extracted disc under `assets/`, including `assets/default.xex`. Place the TU6 file under `assets/title-update/596F9615/` and both packs under `assets/dlc-packages/4D5307DC/00000002/`. See `launcher/game_files.py` for the pins. Keep a backup of your inputs and keep generated game files private.
3. Create the `out/launcher/` directory. Generate the disc inventory from the original ISO with `python -B -m launcher.disc_import "path/to/Crackdown.iso" out/launcher/disc-manifest.json`. The importer verifies the expected digest. Run `python -B tools/prepare_launcher_icon.py` for the original 64×64 thumbnail from Free-For-All.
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
python -B tools/test_check_updates.py
python -B tools/test_mods.py
```

On Linux, `python3 -B linux/test_launcher.py` checks the launcher with temporary files. With GTK 3 and a desktop session, `python3 -B linux/test_frontend.py` checks focus, controls and layout in an offscreen window.

Each component retains its own terms. See [credits and notices](docs/CREDITS.md).
