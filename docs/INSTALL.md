# Install Crackdown: The Agency Edition

[Project home](../README.md) · [Linux requirements](LINUX.md) · [Controls](../CONTROLS.md) · [0.1.7 release notes](RELEASE_NOTES_0.1.7.md)

If you downloaded the [0.1.7 Windows ZIP or experimental Linux archive](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.7), extract the entire archive into a new writable folder and skip to [Gather your files](#gather-your-files). If you cloned the project or used **Code → Download ZIP**, follow the [main branch instructions](#install-from-the-main-branch). Keep the included compiler and support folders together with the launcher. Allow **10 GB of free space** beyond your original game files, plus room for saves and caches.

On Linux, choose a native filesystem such as ext4 that allows executables. In WSL, use your Linux home directory. Windows-mounted drives can lack the atomic rename operation that setup needs to finish. Keep the bundled `lib/` folder with the game. Check the [Linux requirements](LINUX.md#requirements) before launch.

> [!IMPORTANT]
> **Already playing?** Close the game and [back up your saves, settings and mods](#saves-and-updates). In the 0.1.6 or refreshed 0.1.5 launcher, choose **Settings → Check for updates → Install**, then [prepare the updated files](#future-standalone-updates). If you only see a link, [upgrade in place](#upgrade-in-place) or [install in a fresh folder](#manual-installation).

## Install from the main branch

1. Extract the **Code → Download ZIP** archive or open your clone in a writable folder. Leave the installer scripts with the rest of the project. The separate `-Source.zip` release asset is for developers.
2. On **Windows**, double-click `Install Crackdown.cmd`. On **Linux**, run `bash install.sh` with Bash, curl, tar, sha256sum and Python 3.10+ available.
3. Open the newly created **Crackdown Windows** or **Crackdown Linux** folder. Use the `assets/` folder and `recomplauncher.json` inside it. The top-level source manifest is a build input.

The installer fetches only your platform package from the [0.1.7 release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.7) and verifies its SHA-256 before extraction. For offline setup, place that exact ZIP or tar.gz beside the installer with its original filename. Existing installation folders are left alone. If your system blocks scripts, extract the platform package directly.

## Gather your files

Use **one** original Xbox 360 disc image (`.iso`) or a complete extracted disc folder with `default.xex` at its root. Keep the original `$SystemUpdate` directory. The supported disc has title ID `4D5307DC` and media ID `596F9615`.

Keep the disc outside any ZIP or RAR. Put the three packages below in `assets/` as loose files or inside unencrypted, single-volume ZIPs or RARs. The bundled reader supports non-solid RAR4 and RAR5. You can combine packages in one archive and put them in subfolders. Keep one copy of each package with its original filename.

| Required package | Filename |
| --- | --- |
| Title Update 6 | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All Pack | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play Pack | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

## Choose a launcher

### RecompLauncher

1. Add the extracted package as a local developer entry. Choose the folder containing `recomplauncher.json`.
2. Select your ISO or extracted disc folder. Leave a package selector blank if the file or its ZIP or RAR is in `assets/` or the selected disc folder. For packages elsewhere, select the loose files.
3. Run setup and wait for it to finish. Choose **Play**.

### Standalone launcher

Put the ISO or extracted disc folder beside the update and DLC in the package’s `assets/` folder. Here is one example using an ISO and loose files.

```text
assets/
├── SETUP.txt
├── Crackdown.iso
├── TU_16L61US_0000004000000.00000000001G1
├── AA10729E62721B4EAF674486684E31CD9B94AC4F4D
└── E4DDBC100F97B6954B84E82ED807E79B5A4314C04D
```

| Platform | Start the launcher | Choose |
| --- | --- | --- |
| Windows | `Crackdown Launcher.exe` | **Install → Prepare files** |
| Linux | `./Crackdown.sh` | **Install → Prepare from assets** |

Check all four rows before preparing the game. If an item is missing or invalid, correct it in `assets/` and refresh. After setup, **Install** becomes **Play**. Use **Game files** to check an existing installation. On Windows, you can also use **Play Crackdown.exe** for future launches. For Linux setup without the graphical launcher, run `./linux/recomplauncher.sh prepare` from the package folder.

Both launchers verify your files and use XEXRecomp and the bundled compiler to build the game locally. The first build can take a while. Keep the hidden `assets/.installed/` folder if setup creates it and leave `assets/.crackdown-ready-v3.json` in place. An older readiness file can stay alongside it. The game loads the update and both packs automatically.

## Steam Deck and Proton

Native Linux uses Vulkan. To try Direct3D 11 or 12 through Proton, use the Windows package with a Steam shortcut or add it to the Linux installation and select **Settings → Renderer**. The second option needs `umu-run`. Follow the [Steam Deck instructions](LINUX.md#steam-deck-and-controllers). Native and Windows builds keep separate saves, settings and game modules. Both Proton paths are experimental.

## Optional mod

1. Finish setup with both packs, close the game and open **Mods → Judge Dredd → Download and install**. The launcher automatically downloads the original mod from v0.1.3, checks it and builds the appearance from your game files. For Proton, use the Windows launcher.
2. Choose **Play** and select the last Agent in **Campaign → Browse Agent Appearance Options**. Select a standard Agent before disabling the mod. Close the game, then use **Mods → Disable** or **Enable**.

If you already installed Judge Dredd, you can copy the complete `mods/judge-dredd/` folder to the same empty location in the new installation with the game and launcher closed. Include the `enabled` file if present.

If a 0.1.5 copy downloaded before the launcher refresh cannot install or repair the mod, follow the [manual installation steps](#manual-installation) using the current platform download. Existing installed appearances still work.

## Saves and updates

RecompLauncher uses instance 7 in this installation. The standalone launcher also defaults to instance 7. Close the game and back up your saves, settings and `mods/` folder before updating.

| Platform | Instance 7 saves | Game settings |
| --- | --- | --- |
| Windows | `game/hdd7/` | `game/settings.toml` |
| Linux | `hdd7/` | `settings.toml` |

If you selected another instance in the Linux launcher, back up its folder instead. Instance 1 uses `hdd/` and instances 2 through 8 use `hdd2/` through `hdd8/`.

### Upgrade in place

If **Check for updates** only shows a release link, use the helper in the [0.1.7 Source ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.7/Crackdown-The-Agency-Edition-0.1.7-Source.zip) once. This applies to standalone 0.1.3 and the original 0.1.5 download. If the launcher offers **Install**, follow the [standalone update steps](#future-standalone-updates) instead.

1. Back up your saves, settings and mods. Close the game and launcher. Extract the Source ZIP separately.
2. In your existing installation, create a folder named `Crackdown-Update` beside `recomplauncher.json`. Copy only `check_updates.py` and `incremental.py` from the extracted source’s `launcher/` folder into it.
3. Open a terminal in your existing installation folder. Run the command for your platform to download and install the **latest stable version**.

**Windows PowerShell**

```powershell
.\support\payload\python\python.exe -I -B .\Crackdown-Update\incremental.py --install latest
```

**Linux**

```sh
python3 -I -B Crackdown-Update/incremental.py --install latest
```

When the update finishes, reopen the launcher and choose **Game files → Prepare files** on Windows or **Game files → Prepare from assets** on Linux. Use [Settings](#future-standalone-updates) for future updates.

### Manual installation

Use this method to start fresh or replace an earlier 0.1.5 download. Keep your previous installation and a separate backup until you have checked your progress in the new version.

1. Download the [0.1.7 Windows ZIP or Linux archive](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.7) and extract it into a new writable folder. Leave the old installation intact.
2. For an independent installation, [supply your original inputs](#gather-your-files) or copy your complete hidden `assets/.installed/` folder to the same location in the new package. To share an existing complete `assets/` folder instead, put the extracted package folder and that `assets/` folder side by side under the same parent. Leave the new package’s own `assets/SETUP.txt` in place. Keep the shared folder in place for as long as you use it.
3. Run [standalone setup](#standalone-launcher) in the new folder to build the matching game module and menus. Close the launcher before pressing **Play**.
4. Copy the backed-up save folder and settings file to the [matching locations](#saves-and-updates) in the new installation. If you had [Judge Dredd](#optional-mod) installed, copy that folder too. Keep your other mods backed up until you confirm compatibility.
5. Reopen the launcher. If you use another Linux instance, select it under **Settings → Profile** and choose **Apply and return**. Choose **Play** and check your progress and settings.

**RecompLauncher** manages catalog installations separately. When 0.1.7 is available in your catalog, update through RecompLauncher and run setup again.

### Future standalone updates

Close the game, open **Settings → Check for updates** and choose **Install** when a newer version is available. For 0.1.7, the launcher downloads and verifies the full platform archive. It keeps unchanged files in place, removes obsolete unmodified package files and preserves saves, settings, installed mods and imported game assets. A conflict with a file you edited stops the update. Back up that file and move it aside before retrying.

Windows restarts the launcher automatically. Reopen it on Linux. After updating to 0.1.7, select **Game files → Prepare files** on Windows or **Game files → Prepare from assets** on Linux. Keep the included `support/SHA256SUMS` file in place.

If your launcher only shows a link to the release, use the [one-time helper](#upgrade-in-place) or [install in a new folder](#manual-installation).

## Troubleshooting

- **Missing or mismatched files** — Check the disc IDs and package names above. If you extracted the disc, include every disc file and preserve capitalization on Linux.
- **Incomplete installation** — Close the game. If setup reports an incomplete `assets/.installed/` folder, move that folder aside, check your original inputs and run setup again.
- **Play unavailable** — Open **Install** or **Game files**, check the reported problem and repeat preparation. Setup reuses a verified, unchanged game module.
- **Linux shows the original Display Settings** — Close the game and run **Game files → Prepare from assets**. Start through `./Crackdown.sh` or RecompLauncher so Play can repair outdated PC menus and traffic files. If setup reports an unexpected file in `native-menus/`, move that file outside the folder and retry.

Errors appear on screen. Logging is off by default. For a private diagnostic log, open **Settings** in the standalone launcher and enable **Diagnostics for one run** on Windows or **Save logs for next setup or game only** on Linux. On Linux, choose **Apply and return**. Retry setup or start the game from that same launcher. Logging resets after one run.

Setup writes `launcher/logs/prepare.log`. Game logs go to `game/logs/` on Windows or `logs/` on Linux. Keep logs private. The Windows Play shortcut and managed launches keep diagnostics off.
