# Install Crackdown: The Agency Edition

[Project home](../README.md) · [Linux requirements](LINUX.md) · [Controls](../CONTROLS.md)

If you downloaded the [Windows or Linux release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/latest), extract the entire archive into a new writable folder and skip to [Gather your files](#gather-your-files). If you cloned the project or used **Code → Download ZIP**, follow the main branch instructions below. Keep the included compiler and support folders together with the launcher. Allow **10 GB of free space** beyond your original game files, plus room for saves and caches.

On Linux, choose a native filesystem such as ext4 that allows executables. In WSL, use your Linux home directory. Windows-mounted drives can lack the atomic rename operation that setup needs to finish. Keep the bundled `lib/` folder with the game. Check the [Linux requirements](LINUX.md#requirements) before launch.

> [!IMPORTANT]
> **Run setup once for 0.1.2**, even if you played an earlier version. Close the game, [back up your saves and settings](#saves-and-updates) and extract the complete package into a fresh folder. With your files in place, choose **Game files → Prepare files** on Windows, **Game files → Prepare from assets** on Linux, or run setup in RecompLauncher. This rebuilds the game module with the water fix. Copying only the new executables skips that step.

## Install from the main branch

1. Extract the source ZIP or open your clone in a writable folder. Leave the installer scripts with the rest of the project.
2. On **Windows**, double-click `Install Crackdown.cmd`. On **Linux**, run `bash install.sh` with Bash, curl, tar, sha256sum and Python 3.10+ available.
3. Open the newly created **Crackdown Windows** or **Crackdown Linux** folder. Use the `assets/` folder and `recomplauncher.json` inside it. The top-level source manifest is a build input.

The installer fetches only the platform package from the 0.1.2 release and verifies its SHA-256 before extraction. For offline setup, place that exact ZIP or tar.gz beside the installer with its original filename. Existing installation folders are left alone. If your system blocks scripts, use the [platform release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.2) directly.

## Gather your files

Use **one** original Xbox 360 disc image (`.iso`) or a complete extracted disc folder with `default.xex` at its root. Keep the original `$SystemUpdate` directory. The supported disc has title ID `4D5307DC` and media ID `596F9615`.

You also need all three packages below. Unpack any ZIP or RAR archives first. Leave the raw package files intact and keep their names exactly as shown.

| Required package | Filename |
| --- | --- |
| Title Update 6 | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All Pack | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play Pack | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

## Choose a launcher

### RecompLauncher

1. Add the extracted package as a local developer entry. Choose the folder containing `recomplauncher.json`.
2. Select your ISO or extracted disc folder. Select the update and both DLC files. You can leave a selector blank if its file is already in `assets/` or the selected disc folder.
3. Run setup and wait for it to finish. Choose **Play**.

### Standalone launcher

Place the ISO or extracted disc folder and all three raw files directly inside the package’s `assets/` folder. For example, if you use an ISO, the folder should look like this.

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
| Windows | `Crackdown Launcher.exe` | **Game files → Prepare files** |
| Linux | `./Crackdown.sh` | **Game files → Prepare from assets** |

Choose **Play** when setup finishes. On Windows, you can also use **Play Crackdown.exe** for future launches. For Linux setup without the graphical launcher, run `./linux/recomplauncher.sh prepare` from the package folder.

Both launchers verify your files and use XEXRecomp and the bundled compiler to build the game locally. The first build can take a while. Keep the hidden `assets/.installed/` folder if setup creates it and leave `assets/.crackdown-ready-v3.json` in place. An older readiness file can stay alongside it. The game loads the update and both packs automatically.

## Saves and updates

RecompLauncher uses instance 7 in this installation. The standalone launcher also defaults to instance 7. Close the game and back up your saves and settings before updating.

| Platform | Instance 7 saves | Game settings |
| --- | --- | --- |
| Windows | `game/hdd7/` | `game/settings.toml` |
| Linux | `hdd7/` | `settings.toml` |

If you selected another instance in the Linux launcher, back up its folder instead. Instance 1 uses `hdd/` and instances 2 through 8 use `hdd2/` through `hdd8/`.

Keep your previous installation while you prepare the new version. To reuse an existing complete `assets/` tree, extract the new package beside it so the package folder and `assets/` share a parent. Leave the new package’s own `assets/SETUP.txt` in place. Setup can verify the existing files there without making a second disc copy.

With the game closed, copy your backed-up save folder and settings file to the corresponding locations in the new installation. If you use another Linux instance, select that profile under **Settings → Profile** and choose **Apply and return**. Check that your progress appears before removing the old folder. Keep any shared `assets/` tree in place.

In the standalone launcher, **Settings → Check for updates** checks [GitHub Releases](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases) for a newer published stable version. Follow the release link to download and install it manually. RecompLauncher manages updates for catalog installs.

## Troubleshooting

- **Missing or mismatched files** — Check the disc IDs and package names above. If you extracted the disc, include every disc file and preserve capitalization on Linux.
- **Incomplete installation** — Close the game. If setup reports an incomplete `assets/.installed/` folder, move that folder aside, check your original inputs and run setup again.
- **Play unavailable** — Check the error in **Game files** and repeat preparation. Setup reuses a verified, unchanged game module.
- **Linux shows the original Display Settings** — Close the game and run **Game files → Prepare from assets**. Start through `./Crackdown.sh` or RecompLauncher so Play can repair outdated PC menus and traffic files. If setup reports an unexpected file in `native-menus/`, move that file outside the folder and retry.

Errors appear on screen. Logging is off by default. For a private diagnostic log, open **Settings** in the standalone launcher and enable **Diagnostics for one run** on Windows or **Save logs for next setup or game only** on Linux. On Linux, choose **Apply and return**. Retry setup or start the game from that same launcher. Logging resets after one run.

Setup writes `launcher/logs/prepare.log`. Game logs go to `game/logs/` on Windows or `logs/` on Linux. Keep logs private. The Windows Play shortcut and managed launches keep diagnostics off.
