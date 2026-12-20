# Crackdown: The Agency Edition

Return to Pacific City in an unofficial native PC recompilation of **Crackdown** for Windows and Linux. The Agency Edition adds mouse and keyboard controls, PC graphics settings and a portable launcher to the original Xbox 360 game.

Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **[TGP482](https://github.com/TGP482)** and contributors. [Full credits](docs/CREDITS.md)

**[Downloads](#downloads)** · **[Installation](docs/INSTALL.md)** · **[Controls](CONTROLS.md)** · **[Source and build notes](SOURCE.md)** · **[Linux](docs/LINUX.md)** · **[0.1.6 release notes](docs/RELEASE_NOTES_0.1.6.md)** · **[Report a bug](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues)**

## What’s changed in 0.1.6

- **City driving.** DX12 prepares texture memory earlier to reduce frame spikes around busy streets and bridge exits. Building detail, draw distance and lighting stay the same.
- **Water.** The black gap at the East Coast Ferry dock is fixed. Reflections now reach the shoreline.
- **Achievements.** Unlocks show the award picture, name and Gamerscore in an animated banner with a new chime.
- **Diagnostics.** Extra frame and input checks run only when you opt in for a session. [See the release notes](docs/RELEASE_NOTES_0.1.6.md) for details.

![The animated Windows launcher showing Agency Tower and the Play, Game files and Settings buttons](docs/images/launcher.png)

> [!IMPORTANT]
> **0.1.6 is an early build.** You need your own supported Xbox 360 disc, Title Update 6, Free-For-All and Four-Play. Native Linux support is experimental.

**Updating from 0.1.5?** Close the game, [back up your saves, settings and mods](docs/INSTALL.md#saves-and-updates), then choose **Settings → Check for updates → Install**. Reopen the launcher on Linux. Under **Game files**, choose **Prepare files** on Windows or **Prepare from assets** on Linux before playing.

If your launcher only shows a release link, follow the [one-time upgrade instructions](docs/INSTALL.md#upgrade-in-place) or [install in a fresh folder](docs/INSTALL.md#manual-installation). For catalog installations, update through RecompLauncher.

## Downloads

Choose your platform to play. The source ZIP is for developers.

| Package | Choose it for |
| --- | --- |
| [Crackdown-The-Agency-Edition-0.1.6-Windows.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Windows.zip) | Windows x64 with Direct3D 12 by default, or the Windows companion for [Proton on Linux](docs/LINUX.md) |
| [Crackdown-The-Agency-Edition-0.1.6-Linux-experimental.tar.gz](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Linux-experimental.tar.gz) | Native x86-64 Linux with Vulkan |
| [Crackdown-The-Agency-Edition-0.1.6-Source.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.6/Crackdown-The-Agency-Edition-0.1.6-Source.zip) | Reviewed project source and selected developer tools |

**Optional mod** — After setup, open **Mods → Download and install** to add [Judge Dredd](docs/INSTALL.md#optional-mod). The launcher verifies the original mod package and builds the appearance locally.

### Already cloned the repository or used Code → Download ZIP?

Open the extracted project folder and double-click **Install Crackdown.cmd** on Windows or run `bash install.sh` on Linux. The installer downloads and verifies the 0.1.6 package, then creates **Crackdown Windows** or **Crackdown Linux** in that folder. Open the new folder and start at step 2 below. [Offline setup and troubleshooting](docs/INSTALL.md#install-from-the-main-branch)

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
- **Launcher** settings include **Skip intro**, **Check for updates** and one-session diagnostics. The standalone launcher can [download and install newer versions](docs/INSTALL.md#future-standalone-updates) directly. Logging is off by default.

## What’s been tested

We recommend **Direct3D 12** for city driving on Windows. We tested campaign driving and the ferry fix in Windows development builds. The 0.1.6 packages passed clean setup and upgrades from the refreshed 0.1.5 launcher on Windows and on native Linux under WSL. We have yet to verify gameplay in the final packages, a full playthrough, all DLC activities, physical Linux hardware, Steam Deck or Proton.

Press **F10** for the RexLiveless Guide. Solo play works offline. Local co-op tests used two clients and a test service. Public matchmaking remains unverified, and the game can show a sign-in warning even after Guide login. Player voice chat is unavailable.

## Source and building

The [launcher](launcher/), [Linux port](linux/), [game integration](src/), [XEXRecomp code](sdk/) and [build tools](tools/) are on this branch. See [SOURCE.md](SOURCE.md) for prerequisites, the omitted upstream SDK file and offline tests. Point RecompLauncher at the **installed platform folder** containing its runtime and manifest.

## Reporting issues

[Open an issue](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues/new) with the version, operating system, GPU, renderer, game mode and steps to reproduce. Keep game files, account details, saves and raw diagnostics private.

## Acknowledgments

The original **Crackdown** was developed by **Realtime Worlds** and published by **Microsoft Game Studios**. This independent project has no affiliation with the original developers or publisher. The platform packages include the original 64×64 application icon. You supply all playable game content. See [credits and third-party notices](docs/CREDITS.md) for the people and projects behind the port.
