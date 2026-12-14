# Crackdown: The Agency Edition for Linux

This x86-64 Linux build uses Vulkan. Setup needs your own disc, Title Update 6, Free-For-All and Four-Play. The package includes the application icon. It builds the game module and prepares menu and traffic files locally.

## Requirements

The 0.1.1 Linux package includes **FAudio**, SDL2 and libstb. Keep the `lib/` folder with the game.

- Use an x86-64-v2 CPU, glibc 2.35 or compatible, a C++ runtime compatible with GCC 12, Python 3.10+, libcrypto.so.3 and libpng16.
- Install a Vulkan 1.3 driver for your GPU with push descriptors, BC textures, dynamic rendering and synchronization2.
- The graphical launcher uses PyGObject, GTK 3 and the SVG loader. Online Guide features require libcurl and CA certificates.

On Ubuntu 22.04 the relevant packages include `python3`, `python3-gi`, `gir1.2-gtk-3.0`, `librsvg2-common`, `libssl3`, `libpng16-16`, `libstdc++6` and `libvulkan1`. For online Guide features add `libcurl4` and `ca-certificates`.

## Start the game

1. Extract the archive to a writable native Linux filesystem such as ext4 with execute permission. In WSL, use your Linux home directory. Windows mounts can lack the atomic rename operation that protects existing files. Open the extracted folder and run `sha256sum -c SHA256SUMS`.
2. Follow the [installation guide](INSTALL.md). Put your disc image and the three unpacked packages in `assets/`. An existing extracted `assets` tree next to the package also works.
3. Run `./Crackdown.sh` and choose **Game files → Prepare from assets**. Wait for local XEXRecomp translation and compilation to finish. For headless setup run `./linux/recomplauncher.sh prepare`. Keep `assets/.installed` and the readiness marker after setup.
4. Choose **Play**. To verify files from a terminal run `./Crackdown.sh --check`. To start directly run `./Crackdown.sh --play --instance 7`.

## Portable data

Each instance has separate local saves in `hdd`, `hdd2` through `hdd8` beside the Linux binary. Instance 7 starts a separate Linux profile. The launcher does not import Windows saves or settings. The local graphics and controls file is `settings.toml`. Keep your save folders when updating. Use a private writable location because first launch also builds caches and extracts owned content.

The Linux renderer is Vulkan. D3D12-specific visual enhancements are unavailable. Worker vertex reuse stays off. Logs are off by default. Choose **Settings → Save logs for next setup or game only → Apply and return** to record one session. Setup uses `launcher/logs/prepare.log`. Game sessions use `logs/` and include frame timing diagnostics. The terminal equivalent for gameplay is `./Crackdown.sh --diagnostic --play`. Keep diagnostic logs private. If startup fails, run `ldd ./Crackdown` to check shared libraries, `vulkaninfo --summary` to check the active graphics device and `./Crackdown --check` to verify the game module loader.

The native Linux tests used WSL 2 with software Vulkan. Physical Linux GPU performance, Steam Deck, Proton, full campaign play, physical surround sound and network play remain unverified.
