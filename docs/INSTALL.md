# Install Crackdown: The Agency Edition

[Project home](../README.md) · [Linux requirements](LINUX.md) · [Controls](../CONTROLS.md) · [0.1.5 release notes](RELEASE_NOTES_0.1.5.md)

If you downloaded the [0.1.5 Windows ZIP or experimental Linux archive](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.5), extract the entire archive into a new writable folder and skip to [Gather your files](#gather-your-files). If you cloned the project or used **Code → Download ZIP**, follow the [main branch instructions](#install-from-the-main-branch). Keep the included compiler and support folders together with the launcher. Allow **10 GB of free space** beyond your original game files, plus room for saves and caches.

On Linux, choose a native filesystem such as ext4 that allows executables. In WSL, use your Linux home directory. Windows-mounted drives can lack the atomic rename operation that setup needs to finish. Keep the bundled `lib/` folder with the game. Check the [Linux requirements](LINUX.md#requirements) before launch.

> [!IMPORTANT]
> **Already playing an earlier version?** Close the game and [back up your saves, settings and mods](#saves-and-updates). You can update in place with the incremental updater or install the full package in a fresh folder. Run setup once for 0.1.5 to rebuild the game module and prepare the menus.

## Install from the main branch

1. Extract the **Code → Download ZIP** archive or open your clone in a writable folder. Leave the installer scripts with the rest of the project. The separate `-Source.zip` release asset is for developers.
2. On **Windows**, double-click `Install Crackdown.cmd`. On **Linux**, run `bash install.sh` with Bash, curl, tar, sha256sum and Python 3.10+ available.
3. Open the newly created **Crackdown Windows** or **Crackdown Linux** folder. Use the `assets/` folder and `recomplauncher.json` inside it. The top-level source manifest is a build input.

The installer fetches only your platform package from the [0.1.5 release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.5) and verifies its SHA-256 before extraction. For offline setup, place that exact ZIP or tar.gz beside the installer with its original filename. Existing installation folders are left alone. If your system blocks scripts, extract the platform package directly.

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

1. Finish setup with both packs and close the game. Open **Mods** in the Windows or native Linux launcher and choose **Download and install** for Judge Dredd.
2. The launcher verifies `Crackdown-Judge-Dredd.zip` from the [matching GitHub release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.5) and builds the appearance locally from your installed files. Leave the generated files in `mods/`. The launcher handles the download and extraction.
3. Choose **Play** and find Judge Dredd at the end of **Campaign → Browse Agent Appearance Options**. To switch back, select a standard Agent in Campaign, close the game and choose **Mods → Disable**. Use **Enable** to restore the installed mod.

If you use Proton, install the mod in the Windows package with its own launcher. Each installation builds its own copy.

## Saves and updates

RecompLauncher uses instance 7 in this installation. The standalone launcher also defaults to instance 7. Close the game and back up your saves, settings and `mods/` folder before updating.

| Platform | Instance 7 saves | Game settings |
| --- | --- | --- |
| Windows | `game/hdd7/` | `game/settings.toml` |
| Linux | `hdd7/` | `settings.toml` |

If you selected another instance in the Linux launcher, back up its folder instead. Instance 1 uses `hdd/` and instances 2 through 8 use `hdd2/` through `hdd8/`.

### Incremental updates

The standalone updater installs the latest published stable release with a higher version number. If you already have a 0.1.5 preview, use [manual installation](#manual-installation) to switch to another build of 0.1.5.

- **Standalone 0.1.0 through 0.1.3.** Close the game and launcher. Extract [Crackdown-Update.zip](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.5/Crackdown-Update.zip) into the existing installation so `Crackdown-Update/` is beside `recomplauncher.json`. On Windows run **Update Windows.cmd** inside `Crackdown-Update/`. On Linux run `sh "Crackdown-Update/Update Linux.sh"` from the installation root. After a successful update you can remove the separate `Crackdown-Update/` folder.
- **Standalone with built-in updates.** Choose **Settings → Check for updates**. If an **Install** button appears, confirm the version and let the update finish. Windows restarts the launcher automatically. Reopen it yourself on Linux.
- **RecompLauncher.** Update catalog installations through RecompLauncher and run setup again.

After a standalone update, open the launcher and choose **Game files → Prepare files** on Windows or **Game files → Prepare from assets** on Linux. If the launcher shows **Install** instead, choose it to reach the same preparation screen.

Keep `support/SHA256SUMS` or the older top-level `SHA256SUMS`. The updater checks the installation against that inventory. It downloads and verifies only missing or changed package files, then removes obsolete files that still match the old inventory. Locally modified obsolete files stay in place. A local change that would be overwritten stops the update. Back up the named file, move it aside and retry. The updater keeps your saves, settings, mods and imported game assets in place.

### Manual installation

Download the [full platform package](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.5) and extract it into a fresh folder. Keep your previous installation while you prepare the new version. To reuse an existing complete `assets/` tree, extract the new package beside it so the package folder and `assets/` share a parent. Leave the new package’s own `assets/SETUP.txt` in place. Setup can verify the existing files there without making a second disc copy. For a fully independent installation, extract elsewhere and [supply your own inputs](#gather-your-files).

With the game closed, copy your backed-up save folder and settings file to the corresponding locations in the new installation. If you use another Linux instance, select that profile under **Settings → Profile** and choose **Apply and return**. Check that your progress appears before removing the old folder. Keep any shared `assets/` tree in place.

## Troubleshooting

- **Missing or mismatched files** — Check the disc IDs and package names above. If you extracted the disc, include every disc file and preserve capitalization on Linux.
- **Incomplete installation** — Close the game. If setup reports an incomplete `assets/.installed/` folder, move that folder aside, check your original inputs and run setup again.
- **Play unavailable** — Open **Install** or **Game files**, check the reported problem and repeat preparation. Setup reuses a verified, unchanged game module.
- **Linux shows the original Display Settings** — Close the game and run **Game files → Prepare from assets**. Start through `./Crackdown.sh` or RecompLauncher so Play can repair outdated PC menus and traffic files. If setup reports an unexpected file in `native-menus/`, move that file outside the folder and retry.

Errors appear on screen. Logging is off by default. For a private diagnostic log, open **Settings** in the standalone launcher and enable **Diagnostics for one run** on Windows or **Save logs for next setup or game only** on Linux. On Linux, choose **Apply and return**. Retry setup or start the game from that same launcher. Logging resets after one run.

Setup writes `launcher/logs/prepare.log`. Game logs go to `game/logs/` on Windows or `logs/` on Linux. Keep logs private. The Windows Play shortcut and managed launches keep diagnostics off.
