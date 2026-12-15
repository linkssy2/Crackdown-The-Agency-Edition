# Crackdown: The Agency Edition

Return to Pacific City in an unofficial native PC recompilation of **Crackdown** for Windows and Linux. The Agency Edition adds mouse and keyboard controls, PC graphics settings and a portable launcher to the original Xbox 360 game.

Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **[TGP482](https://github.com/TGP482)** and contributors. [Full credits](docs/CREDITS.md)

**[Downloads](#downloads)** · **[Installation](docs/INSTALL.md)** · **[Controls](CONTROLS.md)** · **[Source and build notes](SOURCE.md)** · **[Linux](docs/LINUX.md)** · **[0.1.2 release notes](docs/RELEASE_NOTES_0.1.2.md)** · **[Report a bug](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues)**

![The animated Windows launcher showing Agency Tower and the Play, Game files and Settings buttons](docs/images/launcher.png)

> [!IMPORTANT]
> **0.1.2 is an early build.** You need your own supported Xbox 360 disc, Title Update 6, Free-For-All and Four-Play. Native Linux support is experimental.

**New in 0.1.2** — Water reflections return and waves stay consistent across render scales. Choose supply points with the mouse and complete the lock-on tip with free aim. Both launchers support controller navigation. The Linux launcher fits smaller screens and repairs outdated menu files before play.

**Updating from an earlier version?** [Back up your saves and settings](docs/INSTALL.md#saves-and-updates) and extract the full package into a fresh folder. **Run setup once for 0.1.2** to rebuild the game module with the water fix. Choose **Game files → Prepare files** on Windows, **Game files → Prepare from assets** on Linux, or run setup in RecompLauncher.

## Downloads

For the quickest setup, download a platform package below. [Verify your download](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.2/SHA256SUMS.txt) or read the [release notes](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.2).

| Package | Choose it for |
| --- | --- |
| [Crackdown-The-Agency-Edition-0.1.2-Windows.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.2/Crackdown-The-Agency-Edition-0.1.2-Windows.zip) | Windows x64 with Direct3D 12 by default |
| [Crackdown-The-Agency-Edition-0.1.2-Linux-experimental.tar.gz](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.2/Crackdown-The-Agency-Edition-0.1.2-Linux-experimental.tar.gz) | Native x86-64 Linux with Vulkan |
| [Crackdown-The-Agency-Edition-0.1.2-Source.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.2/Crackdown-The-Agency-Edition-0.1.2-Source.zip) | Reviewed project source and selected developer tools |

### Already cloned the repository or used Code → Download ZIP?

Open the extracted project folder and double-click **Install Crackdown.cmd** on Windows or run `bash install.sh` on Linux. The installer downloads and verifies the 0.1.2 package, then creates **Crackdown Windows** or **Crackdown Linux** in that folder. Open the new folder and start at step 2 below. [Offline setup and troubleshooting](docs/INSTALL.md#install-from-the-main-branch)

## First run

1. Extract the platform package into a writable folder with at least **10 GB free** beyond your original files. On Linux use a native filesystem such as ext4.
2. Place **one ISO** or a complete extracted disc folder in `assets/`. Put the three unpacked update and DLC files beside it. The [installation guide](docs/INSTALL.md#gather-your-files) lists the exact filenames and supported disc IDs.
3. Open **Crackdown Launcher.exe** on Windows or run `./Crackdown.sh` on Linux. Choose **Game files** and prepare your files. Setup verifies the disc, compiles the game locally and builds the menu and traffic files.
4. Choose **Play**. Keep `assets/.installed/` after setup. For managed setup, see [RecompLauncher instructions](docs/INSTALL.md#recomplauncher).

## In this edition

- **Controls** include raw mouse look, keyboard rebinding, mouse navigation, controller support and keyboard prompts. Free aim highlights target areas and vehicle parts.
- **Graphics** include adjustable draw distance and detail, a monitor refresh option, manual frame limits and Unlimited. Windows offers Direct3D 12, Direct3D 11 and Vulkan. Windows Direct3D 12 has additional quality options.
- **Interface and audio** include optional HD menus and HUD elements, a clearer minimap and support for 7.1 output.
- **Game modes** include Campaign, Time Trials, Street Racing and Keys to the City. Setup loads the two required packs automatically.
- **Launcher** settings include manual checks for stable GitHub releases and one-session diagnostics. Logging is off by default.

## What’s been tested

Windows Direct3D 12 gameplay checks covered shoreline reflections, supply point travel and the free-aim tip. Native Linux checks under WSL 2 covered setup, menu repair and controller navigation with software Vulkan and a virtual controller. A full playthrough, all DLC activities, physical Linux hardware, Steam Deck and Proton remain unverified.

Press **F10** for the RexLiveless Guide. Solo play works offline. Local co-op tests used two clients and a test service. Public matchmaking remains unverified, and the game can show a sign-in warning even after Guide login. Player voice chat is unavailable.

## Source and building

The [launcher](launcher/), [Linux port](linux/), [game integration](src/), [XEXRecomp code](sdk/) and [build tools](tools/) are on this branch. See [SOURCE.md](SOURCE.md) for prerequisites, the omitted upstream SDK file and offline tests. Point RecompLauncher at the **installed platform folder** containing its runtime and manifest.

## Reporting issues

[Open an issue](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues/new) with the version, operating system, GPU, renderer, game mode and steps to reproduce. Keep game files, account details, saves and raw diagnostics private.

## Acknowledgments

The original **Crackdown** was developed by **Realtime Worlds** and published by **Microsoft Game Studios**. This independent project has no affiliation with the original developers or publisher. The platform packages include the original 64×64 application icon. You supply all playable game content. See [credits and third-party notices](docs/CREDITS.md) for the people and projects behind the port.
