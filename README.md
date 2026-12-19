# Crackdown: The Agency Edition

Return to Pacific City in an unofficial native PC recompilation of **Crackdown** for Windows and Linux. The Agency Edition adds mouse and keyboard controls, PC graphics settings and a portable launcher to the original Xbox 360 game.

Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **[TGP482](https://github.com/TGP482)** and contributors. [Full credits](docs/CREDITS.md)

**[Downloads](#downloads)** · **[Installation](docs/INSTALL.md)** · **[Controls](CONTROLS.md)** · **[Source and build notes](SOURCE.md)** · **[Linux](docs/LINUX.md)** · **[0.1.5 release notes](docs/RELEASE_NOTES_0.1.5.md)** · **[Report a bug](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues)**

![The animated Windows launcher showing Agency Tower and the Play, Game files and Settings buttons](docs/images/launcher.png)

> [!IMPORTANT]
> **0.1.5 is an early build.** You need your own supported Xbox 360 disc, Title Update 6, Free-For-All and Four-Play. Native Linux support is experimental.

**New in 0.1.5** — Set distant terrain, cars and NPC detail independently on **Graphics → page 4**. Toggle **God Mode** and **Infinite Ammo** in the offline **Cheats** menu. The release also changes how Direct3D 12 prepares city geometry, fixes a Windows sign-in freeze and requires a click to change contrast or Small Speaker Mode.

**Updating from an earlier version?** [Back up your saves, settings and mods](docs/INSTALL.md#saves-and-updates). Standalone versions through 0.1.3 can use the one-time updater below. Newer launchers with built-in updates can use **Settings → Check for updates**. Run setup after updating to rebuild the game module. If you already have a 0.1.5 preview, use a [fresh installation](docs/INSTALL.md#manual-installation).

## Downloads

For a fresh installation, download the Windows ZIP or Linux archive. Compare its SHA-256 with [SHA256SUMS.txt](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/SHA256SUMS.txt) from the [0.1.5 release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.5).

| Package | Choose it for |
| --- | --- |
| [Crackdown-The-Agency-Edition-0.1.5-Windows.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/Crackdown-The-Agency-Edition-0.1.5-Windows.zip) | Windows x64 with Direct3D 12 by default, or the Windows companion for [Proton on Linux](docs/LINUX.md) |
| [Crackdown-The-Agency-Edition-0.1.5-Linux-experimental.tar.gz](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/Crackdown-The-Agency-Edition-0.1.5-Linux-experimental.tar.gz) | Native x86-64 Linux with Vulkan |
| [Crackdown-Update.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/Crackdown-Update.zip) | [One-time updater](docs/INSTALL.md#incremental-updates) for older standalone installations |
| [Crackdown-The-Agency-Edition-0.1.5-Source.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/Crackdown-The-Agency-Edition-0.1.5-Source.zip) | Reviewed project source and selected developer tools |

**Optional mod** — After setup, install [Judge Dredd as an Agent](docs/INSTALL.md#optional-mod) via **Mods → Download and install**. The launcher fetches `Crackdown-Judge-Dredd.zip` from the matching release when available online. Keep the mod separate from your disc and DLC files.

### Already cloned the repository or used Code → Download ZIP?

Open the extracted project folder and double-click **Install Crackdown.cmd** on Windows or run `bash install.sh` on Linux. The installer downloads and verifies the 0.1.5 package, then creates **Crackdown Windows** or **Crackdown Linux** in that folder. Open the new folder and start at step 2 below. [Offline setup and troubleshooting](docs/INSTALL.md#install-from-the-main-branch)

## First run

1. Extract the platform package into a writable folder with at least **10 GB free** beyond your original files. On Linux use a native filesystem such as ext4.
2. Place **one ISO** or a complete extracted disc folder in `assets/`. Add the update and both DLC packs as loose files or in [supported ZIP or RAR archives](docs/INSTALL.md#gather-your-files).
3. Open **Crackdown Launcher.exe** on Windows or run `./Crackdown.sh` on Linux. Choose **Install**, check the four items and select **Prepare files** on Windows or **Prepare from assets** on Linux. Setup builds the game locally.
4. Choose **Play**. Keep `assets/.installed/` after setup. For managed setup, see [RecompLauncher instructions](docs/INSTALL.md#recomplauncher).

## In this edition

- **Controls** include raw mouse look, keyboard rebinding, mouse navigation, controller support and keyboard prompts. Free aim highlights target areas and vehicle parts.
- **Graphics** include adjustable draw distance and detail, ultrawide aspect ratios, a frame time graph and a choice of capped or unlimited FPS. Windows offers Direct3D 12, Direct3D 11 and Vulkan. Native Linux uses Vulkan.
- **Interface and audio** include optional HD menus and HUD elements, a clearer minimap and support for 7.1 output.
- **Game modes** include Campaign, Time Trials, Street Racing and Keys to the City. Setup loads the two required packs automatically.
- **Launcher** settings include **Skip intro**, incremental updates and one-session diagnostics. Logging is off by default.

## What’s been tested

We recommend **Direct3D 12** for city performance on Windows. Earlier builds were tested in Los Muertos with Direct3D 11, Direct3D 12 and Vulkan. Prior checks also covered driving, subtitles and the optional Agent. An earlier native Linux build reached Campaign with Judge Dredd under WSL 2 using software Vulkan. Gameplay in the final 0.1.5 packages, a full playthrough, all DLC activities, physical Linux hardware, Steam Deck and Proton remain unverified.

Press **F10** for the RexLiveless Guide. Solo play works offline. Local co-op tests used two clients and a test service. Public matchmaking remains unverified, and the game can show a sign-in warning even after Guide login. Player voice chat is unavailable.

## Source and building

The [launcher](launcher/), [Linux port](linux/), [game integration](src/), [XEXRecomp code](sdk/) and [build tools](tools/) are on this branch. See [SOURCE.md](SOURCE.md) for prerequisites, the omitted upstream SDK file and offline tests. Point RecompLauncher at the **installed platform folder** containing its runtime and manifest.

## Reporting issues

[Open an issue](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues/new) with the version, operating system, GPU, renderer, game mode and steps to reproduce. Keep game files, account details, saves and raw diagnostics private.

## Acknowledgments

The original **Crackdown** was developed by **Realtime Worlds** and published by **Microsoft Game Studios**. This independent project has no affiliation with the original developers or publisher. The platform packages include the original 64×64 application icon. You supply all playable game content. See [credits and third-party notices](docs/CREDITS.md) for the people and projects behind the port.
