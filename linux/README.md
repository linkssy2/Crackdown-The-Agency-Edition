# Crackdown: The Agency Edition for Linux

This x86-64 Linux build uses Vulkan. Setup needs your own disc, Title Update 6, Free-For-All and Four-Play. The package includes the application icon. It builds the game module and prepares menu and traffic files locally.

## Start the game

1. Extract the archive to a writable native Linux filesystem such as ext4 with execute permission. Setup uses an atomic rename that prevents overwriting existing files. In WSL, use your Linux home directory. Setup failed on a Windows drive mounted under `/mnt/`. Open the extracted folder and run `sha256sum -c support/SHA256SUMS`.
2. Put your disc image or extracted disc folder in `assets/`, outside the archives. Add TU6 and both DLC packs in any mix of loose files, ZIPs and RARs. Archives must be unencrypted and single-volume. The bundled reader supports non-solid RAR4 and RAR5. Package files can be in subfolders inside each archive. An existing extracted `assets` tree next to the package also works. See `RECOMPLAUNCHER.md` for file names.
3. Run `./Crackdown.sh` and choose **Install**. Check the disc and all three packages, then select **Prepare from assets**. After translation and compilation, **Install** becomes **Play**. For headless setup run `./linux/recomplauncher.sh prepare`. Keep `assets/.installed` and the readiness marker after setup.
4. Choose **Play**. To verify files from a terminal run `./Crackdown.sh --check`. To start directly run `./Crackdown.sh --play --instance 7`.

To add Judge Dredd on native Vulkan, finish setup with both packs, close the game and choose **Mods → Download and install**. Choose the last Agent in Campaign. Select a standard Agent before disabling the mod. Proton uses its own copy of the mod, installed through the Windows launcher. Keep the mod ZIP out of `assets/`.

## Steam Deck and controllers

For a Steam shortcut, select `Crackdown.sh` and leave Steam's forced compatibility tool off. Add `--play` to use the launcher's saved renderer directly. **Vulkan (native)** is the default. At 1280×800 the native game centers its 16:9 image with a 40-pixel border above and below it.

### Direct3D 11 and 12 via Proton (experimental)

1. Finish native setup first. Extract the matching Windows ZIP and put its package folder inside this Linux folder as `windows`. Check that `windows/game/Crackdown.exe` and `windows/support/payload/python/python.exe` exist. The Windows helper can read a prepared `assets/.installed` here. It builds a separate Windows module on first play. For an existing separate Windows installation with its own assets, set `CRACKDOWN_WINDOWS_ROOT` to its full path.
2. Install [umu-launcher](https://github.com/Open-Wine-Components/umu-launcher) and a [Proton](https://github.com/ValveSoftware/Proton) compatibility tool. The launcher looks for `umu-run` on PATH and Proton under Steam. Set `UMU_RUN` to the full executable path and `PROTONPATH` to the Proton directory if needed. The prefix lives in `.proton-prefix` in this Linux folder.
3. In **Settings → Renderer**, use left or right to choose **Direct3D 11 (Proton)** or **Direct3D 12 (Proton)**. Choose **Apply and return**, then **Play**. Check **Options → Graphics → page 3** for the renderer that started. Windows may fall back if your selection is unavailable.

The launcher passes `--deck` to the Windows game automatically. With both output and window set to 1280×800, Direct3D 12 uses the visible 1280×720 picture as the basis for your **Render scale** percentage.

**Saves and settings are separate.** Both Direct3D modes use the Windows package's `game/hdd*` and `game/settings.toml`. Switch back to Vulkan to resume native saves. To start with a different choice once, use `--play --renderer vulkan`, `--play --renderer d3d11` or `--play --renderer d3d12`. A Proton `--dry-run` checks the local launcher dependencies and prints the command. Windows verifies game files on Play. To use Steam's own Proton shortcut with only the Windows package, see `RECOMPLAUNCHER.md`. Physical Deck gameplay is unverified.

### Controls

Use the D-pad or left stick in the launcher, **A** to select and **B** to go back. In **Settings**, use left and right to change profiles, then choose **Apply and return**.

In the game, open **Options → Graphics**. Use **LB** and **RB** to change pages. Press down past **Restore Default Settings** to reach the PC settings on the right. Use **A** to change a value and choose **Apply** to save. In **Controls**, **B** cancels a pending keyboard assignment without changing it.

If you see only the original **Display Settings**, close the game and run **Game files → Prepare from assets**. Launch through `Crackdown.sh` or RecompLauncher so stale menu files can be repaired. If setup reports an unexpected file, move that file outside `native-menus` and retry.

## Requirements

Keep the included `lib/` folder beside the game. It contains FAudio, SDL2, stb, the Linux shader compiler and the audio decoders. SDL3 is linked into the executable.

Use an x86-64-v2 CPU, glibc 2.35 or compatible, a C++ runtime compatible with GCC 12, Python 3.10+, libcrypto.so.3, libpng16 and a Vulkan 1.3 driver with push descriptors, BC textures, dynamic rendering and synchronization2. The graphical launcher also uses PyGObject, GTK 3 and the SVG loader. On Ubuntu 22.04 the relevant packages include `python3`, `python3-gi`, `gir1.2-gtk-3.0`, `librsvg2-common`, `libssl3`, `libpng16-16`, `libstdc++6` and `libvulkan1`. Install a Vulkan driver appropriate for the GPU. For online Guide features, also install `libcurl4` and `ca-certificates` or their equivalents.

## Portable data

Each instance has separate local saves in `hdd`, `hdd2` through `hdd8` beside the Linux binary. Instance 7 starts a separate Linux profile. The launcher does not import Windows saves or settings. The local graphics and controls file is `settings.toml`. Keep your save folders when updating. Use a private writable location because first launch also builds caches and extracts owned content.

The native Linux renderer is Vulkan. Native Vulkan supports HD UI, shadow resolution and city shader preparation. Worker vertex reuse stays off. Logs are off by default. Choose **Settings → Save logs for next setup or game only → Apply and return** to record one session. Native setup uses `launcher/logs/prepare.log`. Game sessions save Vulkan frame times, FPS and upload statistics in `logs/` beside the active executable. The terminal equivalent for gameplay is `./Crackdown.sh --diagnostic --play`. Keep diagnostic logs private. If native startup fails, run `ldd ./Crackdown` to check shared libraries, `vulkaninfo --summary` to check the active graphics device and `./Crackdown --check` to verify the game module loader.

The automated checks cover native startup with software Vulkan and synthetic audio. Hardware performance, full campaign play, physical surround sound and network play need separate testing.
