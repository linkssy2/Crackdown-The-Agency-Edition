# Crackdown: The Agency Edition

Return to Pacific City in an unofficial native PC recompilation of **Crackdown** for Windows and Linux. The Agency Edition adds mouse and keyboard controls, PC graphics settings and a portable launcher to the original Xbox 360 game.

Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **[TGP482](https://github.com/TGP482)** and contributors. [Full credits](docs/CREDITS.md)

**[Downloads](#downloads)** · **[Installation](docs/INSTALL.md)** · **[Controls](CONTROLS.md)** · **[Source and build notes](SOURCE.md)** · **[Linux](docs/LINUX.md)** · **[0.1.10 release notes](docs/RELEASE_NOTES_0.1.10.md)** · **[Report a bug](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues)**

## What’s changed in 0.1.10

- **Play without DLC.** You need your own Xbox 360 disc or extracted game files and Title Update 6. You can add Free-For-All, Four-Play or both at any time. Open **DLC** in the launcher to install, verify or repair each pack.
- **Judge Dredd** uses the original Agent 11 model from either Free-For-All or Four-Play. You only need one of the two packs.
- **Improved ledge grabs at high frame rates.** The Agent now moves toward the ledge in time with the grab animation. This fixes a case where the Agent briefly clipped into a wall while pulling up. The original timing at 30 FPS is unchanged.
- **More reliable standalone updates.** The launcher checks GitHub and GitLab for the newest stable version. On Windows, an interrupted download can retry on the other host when the version, filename, size and SHA-256 all match.
- **RecompLauncher Easy Setup** accepts either pack or neither. Leave the optional fields blank to keep any packs you already installed.

> [!IMPORTANT]
> You need your own supported Xbox 360 disc and **Title Update 6**. Free-For-All and Four-Play are optional. **Linux 0.1.7 users must [move to the AppImage manually](docs/LINUX.md#moving-from-linux-017).** Native Linux support is experimental.

## Downloads

Download 0.1.10 from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10). Both hosts carry the same three files.

| Package | Choose it for |
| --- | --- |
| [Crackdown-The-Agency-Edition-0.1.10-Windows.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.10/Crackdown-The-Agency-Edition-0.1.10-Windows.zip) | Windows x64 with Direct3D 12 by default, or the Windows companion for [Proton on Linux](docs/LINUX.md) |
| [Crackdown-The-Agency-Edition-0.1.10-Linux-x86_64.AppImage](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.10/Crackdown-The-Agency-Edition-0.1.10-Linux-x86_64.AppImage) | Native x86-64 Linux with Vulkan |
| [Crackdown-The-Agency-Edition-0.1.10-Source.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.10/Crackdown-The-Agency-Edition-0.1.10-Source.zip) | Reviewed project source and selected developer tools |

**Optional mod** — After installing Free-For-All or Four-Play, open **Mods → Download and install** to add [Judge Dredd](docs/INSTALL.md#optional-mod). The launcher verifies the original mod package and builds the appearance locally.

## Updating to 0.1.10

[Back up your saves, settings and mods](docs/INSTALL.md#saves-and-updates) before updating.

- **Windows** — Choose **Settings → Check for updates → Install**. When the launcher restarts, choose **Game files → Prepare files** once. If an older launcher only shows a release link, use the [one-time helper](docs/INSTALL.md#upgrade-in-place).
- **Linux** — Replace the AppImage, make it executable and keep your data directory. Run **Game files → Prepare from assets** once. For 0.1.7, follow the [migration guide](docs/LINUX.md#moving-from-linux-017).
- **RecompLauncher** — Use the catalog to update when available, then [run setup and restore your backups](docs/INSTALL.md#recomplauncher).

## First run

Allow at least **10 GB free** beyond your original game files.

1. On **Windows**, extract the complete ZIP and open **Crackdown Launcher.exe**. On **Linux**, make the AppImage executable and open it on a native filesystem such as ext4.
2. Place **one ISO** or a complete extracted disc folder in `assets/` in the Windows installation or `~/.local/share/Crackdown/assets/` on Linux. Add Title Update 6 as a loose file or in a [supported ZIP or RAR archive](docs/INSTALL.md#gather-your-files).
3. Choose **Install**, check the disc and update and select **Prepare files** on Windows or **Prepare from assets** on Linux. Setup builds the game locally.
4. Choose **Play**. Keep the hidden `assets/.installed/` folder after setup. You can add either pack later from **DLC**.

**Cloned the repository or used Code → Download ZIP?** Double-click **Install Crackdown.cmd** on Windows or run `bash install.sh` on Linux. The [branch installers](docs/INSTALL.md#install-from-the-main-branch) verify the download and place the launcher in **Crackdown Windows** or **Crackdown Linux**.

## In this edition

- **Controls** include raw mouse look, keyboard rebinding, mouse navigation, controller support and keyboard prompts. Free aim highlights target areas and vehicle parts.
- **Graphics** include adjustable draw distance and detail, ultrawide aspect ratios, a frame time graph and a choice of capped or unlimited FPS. Windows offers Direct3D 12, Direct3D 11 and Vulkan. Native Linux uses Vulkan.
- **Interface and audio** include optional HD menus and HUD elements, a clearer minimap and support for 7.1 output.
- **Game modes** include Campaign, Time Trials, Street Racing and Keys to the City. Available modes depend on which optional packs you install.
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
