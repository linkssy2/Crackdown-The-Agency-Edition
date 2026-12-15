# Crackdown: The Agency Edition

Extract the full Windows ZIP or native Linux x86-64 archive to a new writable folder. Choose RecompLauncher or the standalone launcher. Setup uses XEXRecomp and the included compiler to build the game module, menus and traffic from your own files. Keep the compiler folder for repairs and updates.

## First run

In RecompLauncher, select your Xbox 360 ISO or the extracted folder containing `default.xex`. Select the three **raw files** below. The three selectors can be left blank when those files are already in `assets` or in the selected extracted tree. This TU6 build requires all three. Unpack any ZIP or RAR files first.

| Input | File |
| --- | --- |
| Title Update 6 | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

For standalone setup, put the ISO or a single extracted game folder and those three files directly inside `assets/`. Allow 10 GB of free space for setup, plus room for saves and caches.

- On Windows, run **Crackdown Launcher.exe** and choose **Game files → Prepare files**.
- On Linux, install on a native filesystem such as ext4. In WSL use your Linux home directory because Windows mounts may lack the required atomic rename. Run `./Crackdown.sh` and choose **Game files → Prepare from assets**. See `LINUX-LAUNCHER.md` for dependencies. For headless setup, run `./linux/recomplauncher.sh prepare`.

Setup verifies each disc file and the three packages. New imports go to `assets/.installed/`. Keep this hidden folder. Failed imports leave the original inputs intact. If setup reports a damaged installation, move the incomplete folder aside, restore the original inputs and run setup again. The first setup compiles 129 files. When it finishes, use **Play** or **Play Crackdown.exe** on Windows. A repeated setup reuses a verified, unchanged module.

When updating from 0.1.1, run **Prepare files** on Windows or **Prepare from assets** on Linux once to rebuild the local game code with the water fix. RecompLauncher also requires this setup step. Keep your existing assets, saves and settings in place.

## Diagnostics

Normal setup and gameplay leave diagnostics off. Errors appear on screen. In the standalone launcher, open **Settings** and enable logging for the next setup or game only. Setup then writes `launcher/logs/prepare.log`. Gameplay writes to `game/logs/` on Windows or `logs/` on Linux. Keep the files private. The Play shortcut and managed launches use normal quiet mode.

## Reuse and updates

Use the D-pad or left stick in the standalone launcher. Press **A** to select and **B** to return. In **Options → Graphics**, switch pages with **LB** and **RB**. Press down past **Restore Default Settings** to reach the PC settings on the right.

For a Steam shortcut on Linux, use `Crackdown.sh` with the launch option `--play` after setup. This checks the generated menus and repairs outdated files before starting. If the game shows only the original **Display Settings**, close it and choose **Game files → Prepare from assets**.

An existing tree with `assets/default.xex`, the disc directories, `assets/title-update/` and `assets/dlc-packages/` works in place. The standalone launchers also recognize an existing sibling `assets` tree beside the extracted package. Keep capitalization intact on Linux. Avoid placing another `assets` folder inside `game/`.

The package root contains `recomplauncher.json`. On Windows the runtime is in `game/` and the private Python runtime is in `support/payload/python/`. On Linux the native runtime sits beside `Crackdown.sh` and uses system Python 3.10 or later. The standalone launcher needs no catalog entry. **Settings → Check for updates** checks this project's published stable GitHub releases on request. Download and install the selected package separately. RecompLauncher handles updates for catalog installs.

Managed Play uses instance 7 in **this installation**. Windows saves and settings live in `game/hdd7/` and `game/settings.toml`. Linux uses `hdd7/` and `settings.toml`. Preserve these when updating. RecompLauncher lists campaign saves, the local profile, achievements and settings. It excludes sign-in data and the installed DLC cache. The build contains no personal profile. Close the game before changing files or updating.

To validate the managed command without starting a game, run the appropriate command from the extracted root.

```powershell
& .\support\payload\python\python.exe -B .\support\payload\setup_backend.py --recomplauncher launch --dry-run
```

```sh
./linux/recomplauncher.sh launch --dry-run
```
