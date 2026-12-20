# Crackdown: The Agency Edition 0.1.6

## What’s changed since 0.1.5

- **Smoother drives through Pacific City.** Direct3D 12 prepares texture memory ahead of time when the GPU has room. The game also copies less particle data and decodes textures faster. These changes target frame spikes in dense areas, including the bridge exit, while keeping building detail, draw distance and lighting intact.
- **East Coast Ferry water fix.** Water and reflections now reach the dock beside the tunnel. This fixes the black gap along the shoreline.
- **Animated achievement notifications.** The award picture expands into a banner showing the achievement name and Gamerscore, accompanied by a new chime. A trophy appears when the picture is unavailable.
- **Less diagnostic work during play.** Normal sessions skip extra input checks and rendering statistics. Turn on diagnostics for one run to record DX12 hitches or see frame times and upload statistics for DX11 and Vulkan.

## Downloads

**[Windows x64 ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Windows.zip)** · **[Linux x86-64 archive (experimental)](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Linux-experimental.tar.gz)** · **[Source ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Source.zip)**

## Updating from 0.1.5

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
