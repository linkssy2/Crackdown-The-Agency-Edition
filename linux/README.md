# Crackdown: The Agency Edition for Linux

Download 0.1.10 from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10). Choose **Settings → Check for updates** to compare stable releases on GitHub and GitLab. Follow the verified release link to replace the AppImage while keeping your data folder. Older clients may require a manual download. Back up saves and settings first.

This x86-64 Linux build uses Vulkan. Setup requires your own game disc and Title Update 6. Free-For-All and Four-Play are optional. The package includes the application icon. It builds the game module and prepares menu and traffic files locally.

## Start the game

1. Make the AppImage executable and run it. Its default data directory is `~/.local/share/Crackdown`. RecompLauncher uses its own managed data directory. The launcher reads the original menus from a supported ISO or extracted disc in the active `assets/` folder, or from the installed files. Setup remains available without the artwork.
2. Put your disc ISO or extracted folder and TU6 in the data directory's `assets/` folder. Choose **Install → Prepare from assets**. Alternatively use RecompLauncher Easy Setup to select the disc and TU6 directly.
3. Choose **Play**. To play directly pass `--play` to the AppImage. For headless installation use `prepare`.

### Updating an AppImage

Close the game, replace the AppImage and make it executable. Keep the same data directory. Run **Game files → Prepare from assets** once to rebuild the game module for the new version. Installed add-ons stay in place.

### Moving from Linux 0.1.7

The 0.1.7 Linux updater expects a tarball. Download the AppImage manually. Close the game and keep the old folder as a backup. The standalone AppImage stores data in `$XDG_DATA_HOME/Crackdown` or, by default, `~/.local/share/Crackdown`.

1. Create the new data directory on a writable native Linux filesystem. Copy your old `assets/.installed` into its `assets/` directory, including the leading dot. If you used a separate disc folder, select it again during setup.
2. Copy your `hdd` and numbered `hdd2` through `hdd8` folders, `settings.toml`, `linux-launcher.json` and any installed `mods/` into the data directory. Copy only what exists and back up any conflicts first.
3. Make the AppImage executable and open it. Run **Prepare from assets** once to rebuild the matching game module. Verify your profile and progress before removing the old installation. Future manual updates can replace the AppImage while retaining the data directory.

### Optional DLC and mods

After setup, close the game and open **DLC**. Put either or both of your packs in `assets/` as loose packages, ZIPs or RARs and choose **Rescan DLC**. Install each pack you want, or choose a file directly if the launcher cannot identify one copy. You can verify or repair each installed pack separately. Base setup leaves the packs alone.

Judge Dredd uses Agent 11 from Free-For-All or Four-Play. Either pack is enough. Once installed, choose **Mods → Download and install** on native Vulkan. Choose the last Agent in Campaign. Select a standard Agent before disabling the mod. Proton uses its own copy of the mod, installed through the Windows launcher. Keep the mod ZIP out of `assets/`.

## Steam Deck and controllers

For a Steam shortcut, select the AppImage and leave Steam's forced compatibility tool off. Add `--play` to use the launcher's saved renderer directly. **Vulkan (native)** is the default. At 1280×800 the native game centers its 16:9 image with a 40-pixel border above and below it.

The AppImage and RecompLauncher use native Vulkan. Direct3D requires a separate Windows installation under Proton. Its settings and saves are separate.

### Controls

Use the D-pad or left stick in the launcher, **A** to select and **B** to go back. In **Settings**, use left and right to change profiles, then choose **Apply and return**.

In the game, open **Options → Graphics**. Use **LB** and **RB** to change pages. Press down past **Restore Default Settings** to reach the PC settings on the right. Use **A** to change a value and choose **Apply** to save. In **Controls**, **B** cancels a pending keyboard assignment without changing it.

If you see only the original **Display Settings**, close the game and run **Game files → Prepare from assets**. Launch through `Crackdown.sh` or RecompLauncher so stale menu files can be repaired. If setup reports an unexpected file, move that file outside `native-menus` and retry.

## Requirements

Keep the included `lib/` folder beside the game. It contains FAudio, SDL2, stb, the Linux shader compiler and the audio decoders. SDL3 is linked into the executable.

Use an x86-64-v2 CPU, glibc 2.35 or compatible, a C++ runtime compatible with GCC 12, Python 3.10+, libcrypto.so.3, libpng16 and a Vulkan 1.3 driver with push descriptors, BC textures, dynamic rendering and synchronization2. The graphical launcher also uses PyGObject, GTK 3 and the SVG loader. On Ubuntu 22.04 the relevant packages include `python3`, `python3-gi`, `gir1.2-gtk-3.0`, `librsvg2-common`, `libssl3`, `libpng16-16`, `libstdc++6` and `libvulkan1`. Install a Vulkan driver appropriate for the GPU. For online Guide features, also install `libcurl4` and `ca-certificates` or their equivalents.

## Portable data

Each instance has separate local saves in `hdd`, `hdd2` through `hdd8` in the data directory. Instance 7 starts a separate Linux profile. The launcher does not import Windows saves or settings. The local graphics and controls file is `settings.toml`. Keep your save folders when updating. Use a private writable location because first launch also builds caches and extracts owned content.

The native Linux renderer is Vulkan. Native Vulkan supports HD UI, shadow resolution and city shader preparation. Worker vertex reuse stays off. Logs are off by default. Choose **Settings → Save logs for next setup or game only → Apply and return** to record one session. Native setup uses `launcher/logs/prepare.log`. Game sessions save Vulkan frame times, FPS and upload statistics in `logs/` in the data directory. The terminal equivalent for gameplay is the AppImage with `--diagnostic --play`. Keep diagnostic logs private. For startup problems, check the active device with `vulkaninfo --summary` and run the AppImage with `--check`.

The automated checks cover native startup with software Vulkan and synthetic audio. Hardware performance, full campaign play, physical surround sound and network play need separate testing.
