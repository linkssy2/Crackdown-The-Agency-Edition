# Crackdown: The Agency Edition

Return to Pacific City in an unofficial native PC recompilation of **Crackdown** for Windows and Linux. The Agency Edition adds mouse and keyboard controls, PC graphics settings and a portable launcher to the original Xbox 360 game.

Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **[TGP482](https://github.com/TGP482)** and contributors. [Full credits](docs/CREDITS.md)

**[Downloads](#downloads)** · **[Installation](docs/INSTALL.md)** · **[Controls](CONTROLS.md)** · **[Source and build notes](SOURCE.md)** · **[Linux](docs/LINUX.md)** · **[0.1.8 release notes](docs/RELEASE_NOTES_0.1.8.md)** · **[Report a bug](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues)**

## What’s changed in 0.1.8

- **Vulkan** prepares more graphics pipelines ahead of time and cuts repeated work when drawing the city. This reduces stutter while driving without lowering building detail, draw distance or lighting quality.
- **Steam Deck scaling** now renders the 16:9 picture at 1280×720 on a 1280×800 screen at 100% scale, with a 40-pixel border above and below.
- **Linux** now ships as a single AppImage. Your game files, saves and settings live separately from the app.
- **HDR output** expands highlights from the original SDR image on supported displays. Enable system HDR, turn on **HDR output** on page 5 of **Graphics**, then apply and restart. SDR remains the default.
- **Controller options** let you adjust right-stick sensitivity from 25% to 200% and set each stick’s dead zone independently. Menu navigation keeps its original response.
- **Movement** — Fixed a bug that could leave the Agent hanging after jumping against the Agency garage shutter at high frame rates.
- **Both launchers** now show the original Pacific City backdrop, logo and menu controls from your ISO, extracted disc or installed files. Setup stays available while you gather your files.
- **RecompLauncher** now uses the same Easy Setup on Windows and Linux, with 28 settings and separate backups for campaign saves, your profile, achievements and settings.

> [!IMPORTANT]
> You need your own supported Xbox 360 disc, Title Update 6, Free-For-All and Four-Play. **Linux 0.1.7 users must [move to the AppImage manually](docs/LINUX.md#moving-from-linux-017).** Native Linux support is experimental.

## Downloads

Choose your platform to play. The source ZIP is for developers.

| Package | Choose it for |
| --- | --- |
| [Crackdown-The-Agency-Edition-0.1.8-Windows.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Windows.zip) | Windows x64 with Direct3D 12 by default, or the Windows companion for [Proton on Linux](docs/LINUX.md) |
| [Crackdown-The-Agency-Edition-0.1.8-Linux-x86_64.AppImage](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Linux-x86_64.AppImage) | Native x86-64 Linux with Vulkan |
| [Crackdown-The-Agency-Edition-0.1.8-Source.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.8/Crackdown-The-Agency-Edition-0.1.8-Source.zip) | Reviewed project source and selected developer tools |

**Optional mod** — After setup, open **Mods → Download and install** to add [Judge Dredd](docs/INSTALL.md#optional-mod). The launcher verifies the original mod package and builds the appearance locally.

## Updating from 0.1.7

[Back up your saves, settings and mods](docs/INSTALL.md#saves-and-updates) before updating.

- **Windows** — Choose **Settings → Check for updates → Install**. When the launcher restarts, choose **Game files → Prepare files** once. If an older launcher only shows a release link, use the [one-time helper](docs/INSTALL.md#upgrade-in-place).
- **Linux** — Keep the old folder, [copy your files into the AppImage data directory](docs/LINUX.md#moving-from-linux-017) and run **Prepare from assets**.
- **RecompLauncher** — Use the catalog to update when available, then [run setup and restore your backups](docs/INSTALL.md#recomplauncher).

## First run

Allow at least **10 GB free** beyond your original game files.

1. On **Windows**, extract the complete ZIP and open **Crackdown Launcher.exe**. On **Linux**, make the AppImage executable and open it on a native filesystem such as ext4.
2. Place **one ISO** or a complete extracted disc folder in `assets/` in the Windows installation or `~/.local/share/Crackdown/assets/` on Linux. Add the update and both packs as loose files or in [supported ZIP or RAR archives](docs/INSTALL.md#gather-your-files).
3. Choose **Install**, check all four items and select **Prepare files** on Windows or **Prepare from assets** on Linux. Setup builds the game locally.
4. Choose **Play**. Keep the hidden `assets/.installed/` folder after setup.

**Cloned the repository or used Code → Download ZIP?** Double-click **Install Crackdown.cmd** on Windows or run `bash install.sh` on Linux. The [branch installers](docs/INSTALL.md#install-from-the-main-branch) verify the download and place the launcher in **Crackdown Windows** or **Crackdown Linux**.

## In this edition

- **Controls** include raw mouse look, keyboard rebinding, mouse navigation, controller support and keyboard prompts. Free aim highlights target areas and vehicle parts.
- **Graphics** include adjustable draw distance and detail, ultrawide aspect ratios, a frame time graph and a choice of capped or unlimited FPS. Windows offers Direct3D 12, Direct3D 11 and Vulkan. Native Linux uses Vulkan.
- **Interface and audio** include optional HD menus and HUD elements, a clearer minimap and support for 7.1 output.
- **Game modes** include Campaign, Time Trials, Street Racing and Keys to the City. Setup loads the two required packs automatically.
- **Launcher** settings include **Skip intro**, **Check for updates** and one-session diagnostics. The Windows launcher can [download and install newer versions](docs/INSTALL.md#future-standalone-updates) directly. Logging is off by default.

## What’s been tested

We recommend **Direct3D 12** for city driving on Windows. We tested Vulkan performance on Windows and verified Linux setup and startup under WSL with software Vulkan. Physical Steam Deck performance, hardware HDR output, Proton, a full playthrough and all DLC activities still need testing.

Press **F10** for the RexLiveless Guide. Solo play works offline. Local co-op tests used two clients and a test service. Public matchmaking remains unverified, and the game can show a sign-in warning even after Guide login. Player voice chat is unavailable.

## Source and building

The [launcher](launcher/), [Linux port](linux/), [game integration](src/), [XEXRecomp code](sdk/) and [build tools](tools/) are on this branch. See [SOURCE.md](SOURCE.md) for prerequisites, the omitted upstream SDK file and offline tests. For managed installs, follow the [RecompLauncher instructions](docs/INSTALL.md#recomplauncher).

## Reporting issues

[Open an issue](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues/new) with the version, operating system, GPU, renderer, game mode and steps to reproduce. Keep game files, account details, saves and raw diagnostics private.

## Acknowledgments

The original **Crackdown** was developed by **Realtime Worlds** and published by **Microsoft Game Studios**. This independent project has no affiliation with the original developers or publisher. The platform packages include the original 64×64 application icon. You supply all playable game content. See [credits and third-party notices](docs/CREDITS.md) for the people and projects behind the port.
