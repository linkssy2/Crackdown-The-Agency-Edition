# Crackdown: The Agency Edition 0.1.7

## What’s changed since 0.1.6

- **Stability.** Fixed a shutdown race in the renderer and added support for three Xbox background task functions used by Crackdown.
- **Direct3D 12.** While shaders compile, the renderer can keep the previous image for a surface that would otherwise briefly appear empty.
- **Windows audio.** The game retries the audio output if a device disconnects. You can keep playing while the device is unavailable.
- **Audio buffering.** The mixer adjusts its queue as playback stabilizes. Preparing space for decoded audio earlier also reduces repeated allocations.

## Downloads

**[Windows x64 ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.7/Crackdown-The-Agency-Edition-0.1.7-Windows.zip)** · **[Linux x86-64 archive (experimental)](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.7/Crackdown-The-Agency-Edition-0.1.7-Linux-experimental.tar.gz)** · **[Source ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.7/Crackdown-The-Agency-Edition-0.1.7-Source.zip)**

## Updating from 0.1.6

1. Close the game and [back up your saves, settings and mods](INSTALL.md#saves-and-updates).
2. In the standalone launcher, choose **Settings → Check for updates → Install**. Windows restarts the launcher automatically. On Linux, reopen it after the update.
3. Open **Game files** and choose **Prepare files** on Windows or **Prepare from assets** on Linux. Once setup finishes, choose **Play**.

The updater downloads the full platform archive, verifies it and replaces only changed files. It keeps your saves, settings, mods and imported game files.

**Only seeing a release link?** The original 0.1.5 launcher and 0.1.3 need the [one-time upgrade helper](INSTALL.md#upgrade-in-place) from the Source ZIP or a [fresh installation](INSTALL.md#manual-installation). For a RecompLauncher installation, update through the catalog when available and run setup again.

## First installation

1. Extract the Windows or Linux package into a writable folder with at least **10 GB free** beyond your original files. On Linux, use a native filesystem and check the [requirements](LINUX.md#requirements).
2. Put your own supported Xbox 360 ISO or complete extracted disc folder, **Title Update 6**, **Free-For-All** and **Four-Play** in `assets/`.
3. Open `Crackdown Launcher.exe` on Windows or run `./Crackdown.sh` on Linux. Choose **Install**, prepare the files, then choose **Play**.

[Installation guide](INSTALL.md) · [Controls](../CONTROLS.md) · [Judge Dredd mod](INSTALL.md#optional-mod) · [Steam Deck and Proton](LINUX.md#steam-deck-and-controllers)

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors.
