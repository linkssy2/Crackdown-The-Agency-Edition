# Install Crackdown: The Agency Edition

[Project home](../README.md) · [Linux requirements](LINUX.md#requirements) · [Controls](../CONTROLS.md) · [0.1.10 release notes](RELEASE_NOTES_0.1.10.md)

Download 0.1.10 from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10). Allow at least **10 GB free** beyond your original game files, plus room for saves and caches.

- **Windows** — Extract the complete ZIP into a writable folder. Keep the launcher, compiler and support folders together. Put your files in the package’s `assets/` folder.
- **Linux** — Make the AppImage executable with `chmod +x Crackdown-The-Agency-Edition-0.1.10-Linux-x86_64.AppImage` and run it. Use a writable native Linux filesystem such as ext4. The default data folder is `~/.local/share/Crackdown/` or `$XDG_DATA_HOME/Crackdown/` if set. Put your files in its `assets/` folder.
- **RecompLauncher** — Follow [Easy Setup](#recomplauncher) in the catalog.

> [!IMPORTANT]
> **Already playing?** Close the game and [back up your saves, settings and mods](#saves-and-updates). Windows users can [update in the launcher](#future-standalone-updates). Linux 0.1.7 users need to [move to the AppImage manually](LINUX.md#moving-from-linux-017).

## Install from the main branch

1. Open your clone or extract **Code → Download ZIP** in a writable folder. The separate Source ZIP on the release page is for developers.
2. On **Windows**, double-click `Install Crackdown.cmd`. On **Linux**, run `bash install.sh` with Bash, curl, sha256sum and Python 3.10+ available.
3. Open the launcher in the new **Crackdown Windows** or **Crackdown Linux** folder and follow the instructions above for your platform’s data folder.

The installer verifies the SHA-256 of your platform download before installation. For offline setup, place that exact ZIP or AppImage beside the installer with its original filename. Existing installation folders are left alone.

## Gather your files

Use **one** original Xbox 360 disc image (`.iso`) or a complete extracted disc folder with `default.xex` at its root. Keep the original `$SystemUpdate` directory. The supported disc has title ID `4D5307DC` and media ID `596F9615`.

Keep the disc outside any ZIP or RAR. Put **Title Update 6** and any optional add-ons in `assets/` as loose files or inside unencrypted, single-volume ZIPs or RARs. The bundled reader supports non-solid RAR4 and RAR5. You can combine packages in one archive and put them in subfolders. Keep one copy of each package with its original filename.

| Package | Filename |
| --- | --- |
| Title Update 6 (required) | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All Pack (optional) | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play Pack (optional) | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

## Choose a launcher

### RecompLauncher

1. Open Easy Setup for the catalog entry. If upgrading, use RecompLauncher’s backup feature before updating through the catalog.
2. Choose your ISO or extracted disc folder. Select the raw Title Update 6 file or put it in the managed `assets/` folder or disc folder as a loose file, ZIP or RAR. Leave both DLC selectors blank for the base game. Select a raw pack file to add it. Blank selections preserve installed packs.
3. Run setup. If upgrading, restore campaign saves, the local profile, achievements and settings in that order. Choose **Play** to start the game directly. Confirm your progress before removing any backup.

### Standalone launcher

Put the ISO or extracted disc folder beside Title Update 6 in your platform’s `assets/` folder. Here is one example using an ISO and loose files.

```text
assets/
├── Crackdown.iso
└── TU_16L61US_0000004000000.00000000001G1
```

| Platform | Start the launcher | Choose |
| --- | --- | --- |
| Windows | `Crackdown Launcher.exe` | **Install → Prepare files** |
| Linux | Open the AppImage | **Install → Prepare from assets** |

Check the disc and update before preparing the game. If an item is missing or invalid, correct it in `assets/` and refresh. After setup, **Install** becomes **Play**. Use **Game files** to check an existing installation. On Windows, you can also use **Play Crackdown.exe** for future launches. For Linux setup without the graphical launcher, pass `prepare` to the AppImage.

Both launchers verify your files and use XEXRecomp and the bundled compiler to build the game locally. The first build can take a while. Keep the hidden `assets/.installed/` folder if setup creates it and leave `assets/.crackdown-ready-v3.json` in place. An older readiness file can stay alongside it. The game loads the update and any verified add-ons automatically.

The launchers read the original menu artwork from your verified ISO, extracted disc or installed files. The built-in menu keeps setup available when artwork is missing.

### Optional DLC

To add Free-For-All or Four-Play later, close the game, put your files in `assets/` and open **DLC** in the standalone launcher. Install, verify or repair each pack separately. The optional Judge Dredd mod needs Agent 11, which is included in either pack.

## Steam Deck and Proton

For native Vulkan, add the AppImage as a Steam shortcut with the forced compatibility tool off. To try Direct3D 11 or 12 through Proton, use the Windows ZIP separately. Native and Windows builds keep separate saves, settings and game modules. See [Steam Deck and controllers](LINUX.md#steam-deck-and-controllers).

## Optional mod

1. Install Free-For-All or Four-Play, close the game and open **Mods → Judge Dredd → Download and install**. The launcher automatically downloads the original mod from the pinned GitLab 0.1.9 release, checks it and builds the appearance from your game files. For Proton, use the Windows launcher.
2. Choose **Play** and select the last Agent in **Campaign → Browse Agent Appearance Options**. Select a standard Agent before disabling the mod. Close the game, then use **Mods → Disable** or **Enable**.

If you already installed Judge Dredd, you can copy the complete `mods/judge-dredd/` folder to the same empty location in the new installation with the game and launcher closed. Include the `enabled` file if present.

If a 0.1.5 copy downloaded before the launcher refresh cannot install or repair the mod, follow the [manual installation steps](#manual-installation) using the current platform download. Existing installed appearances still work.

## Saves and updates

Close the game and back up your save folders, settings and `mods/` before updating. Keep `assets/.installed/`, including the leading dot. Standalone paths below are relative to the Windows installation or the Linux data directory.

| Platform | Instance 7 saves | Game settings |
| --- | --- | --- |
| Windows standalone | `game/hdd7/` | `game/settings.toml` |
| Linux standalone | `hdd7/` | `settings.toml` |
| RecompLauncher | `{data}/hdd7/` | `{data}/settings.toml` |

On Linux keep `linux-launcher.json` and any other profiles you use. Instance 1 uses `hdd/` and instances 2 through 8 use `hdd2/` through `hdd8/`. For managed backups, follow the [RecompLauncher steps](#recomplauncher).

### Future standalone updates

**Windows** — In the standalone launcher, choose **Settings → Check for updates → Install**. The updater verifies the full ZIP, keeps unchanged files and removes obsolete unmodified package files. It preserves saves, settings, mods and imported game files. If an edited file conflicts, back it up and move it aside before retrying. Keep `support/SHA256SUMS` in place. Older launchers check only one host. If that host is unavailable, use the [manual installation steps](#manual-installation).

When the launcher restarts, choose **Game files → Prepare files** once to rebuild the game module. If your launcher only shows a release link, use the [one-time helper](#upgrade-in-place) or [install in a fresh folder](#manual-installation).

**Linux** — The 0.1.7 updater expects a tarball. Follow the [manual migration guide](LINUX.md#moving-from-linux-017) to move to the AppImage. If you already have an AppImage, replace it, make the new file executable and keep the data directory. Choose **Game files → Prepare from assets** once.

### Upgrade in place

On Windows, if **Check for updates** only shows a release link, use the helper in the 0.1.10 Source ZIP on [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10) once. This applies to standalone 0.1.3 and the original 0.1.5 download. If the launcher offers **Install**, follow the [standalone update steps](#future-standalone-updates) instead.

1. Back up your saves, settings and mods. Close the game and launcher. Extract the Source ZIP separately.
2. In your existing installation, create a folder named `Crackdown-Update` beside `recomplauncher.json`. Copy only `check_updates.py` and `incremental.py` from the extracted source’s `launcher/` folder into it.
3. Open a terminal in your existing installation folder. Run the following command to download and install the **latest stable version**.

**Windows PowerShell**

```powershell
.\support\payload\python\python.exe -I -B .\Crackdown-Update\incremental.py --install latest
```

When the update finishes, reopen the launcher and choose **Game files → Prepare files**.

### Manual installation

On Linux 0.1.7 use the [AppImage migration guide](LINUX.md#moving-from-linux-017). On Windows, keep the previous installation and a separate backup until you have checked your progress.

1. Download the 0.1.10 Windows ZIP from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10) and extract it into a new writable folder. Leave the old installation intact.
2. For an independent installation, [supply your original inputs](#gather-your-files) or copy your complete hidden `assets/.installed/` folder to the same location in the new package. To share an existing complete `assets/` folder instead, put the extracted package folder and that `assets/` folder side by side under the same parent. Leave the new package’s own `assets/SETUP.txt` in place. Keep the shared folder in place for as long as you use it.
3. Run [standalone setup](#standalone-launcher) in the new folder to build the matching game module and menus. Close the launcher before pressing **Play**.
4. Copy the backed-up save folder and settings file to the [matching locations](#saves-and-updates) in the new installation. If you had [Judge Dredd](#optional-mod) installed, copy that folder too. Keep your other mods backed up until you confirm compatibility.
5. Reopen the launcher, choose **Play** and check your progress and settings.

## Troubleshooting

- **Missing or mismatched files** — Check the disc IDs and package names above. If you extracted the disc, include every disc file and preserve capitalization on Linux.
- **Incomplete installation** — Close the game. If setup reports an incomplete `assets/.installed/` folder, move that folder aside, check your original inputs and run setup again.
- **Play unavailable** — Open **Install** or **Game files**, check the reported problem and repeat preparation. Setup reuses a verified, unchanged game module.
- **Linux shows the original Display Settings** — Close the game and run **Game files → Prepare from assets**. Start through the AppImage or RecompLauncher so Play can repair outdated PC menus and traffic files. If setup reports an unexpected file in `native-menus/`, move that file outside the folder and retry.

Errors appear on screen. Logging is off by default. For a private diagnostic log, open **Settings** in the standalone launcher and enable **Diagnostics for one run** on Windows or **Save logs for next setup or game only** on Linux. On Linux, choose **Apply and return**. Retry setup or start the game from that same launcher. Logging resets after one run.

Setup writes `launcher/logs/prepare.log`. Game logs go to `game/logs/` on Windows or `logs/` on Linux. Keep logs private. The Windows Play shortcut and managed launches keep diagnostics off.
