# Crackdown: The Agency Edition 0.1.8

## What’s changed since 0.1.7

- **Vulkan** prepares more graphics pipelines ahead of time and cuts repeated work when drawing the city. This reduces stutter while driving without lowering building detail, draw distance or lighting quality.
- **Steam Deck scaling** now renders the 16:9 picture at 1280×720 on a 1280×800 screen at 100% scale, with a 40-pixel border above and below.
- **Linux** now ships as a single AppImage. Your game files, saves and settings live separately from the app.
- **HDR output** expands highlights from the original SDR image on supported displays. Enable system HDR, turn on **HDR output** on page 5 of **Graphics**, then apply and restart. SDR remains the default.
- **Controller options** let you adjust right-stick sensitivity from 25% to 200% and set each stick’s dead zone independently. Menu navigation keeps its original response.
- **Movement** — Fixed a bug that could leave the Agent hanging after jumping against the Agency garage shutter at high frame rates.
- **Both launchers** now show the original Pacific City backdrop, logo and menu controls from your ISO, extracted disc or installed files. Setup stays available while you gather your files.
- **RecompLauncher** now uses the same Easy Setup on Windows and Linux, with 28 settings and separate backups for campaign saves, your profile, achievements and settings.

## Downloads

**[Windows x64 ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Windows.zip)** · **[Linux x86-64 AppImage](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Linux-x86_64.AppImage)** · **[Source ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Source.zip)**

## Updating from 0.1.7

Close the game and [back up your saves, settings and mods](INSTALL.md#saves-and-updates) first.

- **Windows** — Choose **Settings → Check for updates → Install**. The launcher verifies the full ZIP, replaces changed files and restarts. Choose **Game files → Prepare files** once before playing. Your saves, settings, mods and imported game files stay in place.
- **Linux** — **Move to the AppImage manually.** The old updater expects a tarball. Keep your old folder and [copy your files into the new data directory](LINUX.md#moving-from-linux-017), then choose **Prepare from assets**.
- **RecompLauncher** — Back up your data, update through the catalog when available, run Easy Setup and [restore your backups](INSTALL.md#recomplauncher).

If an older Windows launcher only shows a release link, use the [one-time upgrade helper](INSTALL.md#upgrade-in-place) or [install in a fresh folder](INSTALL.md#manual-installation).

## First installation

1. Extract the Windows ZIP or make the Linux AppImage executable and open it. Allow at least **10 GB free** beyond your original game files.
2. Put your own supported Xbox 360 ISO or extracted disc folder, **Title Update 6**, **Free-For-All** and **Four-Play** in `assets/`. On Linux the default folder is `~/.local/share/Crackdown/assets/`.
3. In the launcher, choose **Install**, then **Prepare files** on Windows or **Prepare from assets** on Linux. When setup finishes, choose **Play**.

[Installation guide](INSTALL.md) · [Controls](../CONTROLS.md) · [Judge Dredd mod](INSTALL.md#optional-mod) · [Steam Deck and Proton](LINUX.md#steam-deck-and-controllers)

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors.
