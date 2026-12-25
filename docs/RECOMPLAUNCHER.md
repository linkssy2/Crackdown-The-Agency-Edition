# Crackdown: The Agency Edition

Extract the full Windows ZIP or native Linux x86-64 archive to a new writable folder. Choose RecompLauncher or the standalone launcher. Setup uses XEXRecomp and the included compiler to build the game module, menus and traffic from your own files. Keep the compiler folder for repairs and updates.

## First run

You need one Xbox 360 ISO or an extracted disc folder containing `default.xex`. Keep the disc outside the archives. Put all three packages below in `assets/` in any mix of loose files, ZIPs and RARs. Use unencrypted, single-volume archives containing the actual package files. Subfolders inside an archive are fine. The bundled reader supports non-solid RAR4 and RAR5 archives.

In RecompLauncher, select the ISO or extracted disc folder. Leave each package selector blank if its loose file, ZIP or RAR is in `assets/` or the selected disc folder. To select a package elsewhere, choose the raw file.

| Input | File |
| --- | --- |
| Title Update 6 | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

For standalone setup, put the ISO or a single extracted game folder alongside the packages in `assets/`. Allow 10 GB of free space for setup, plus room for saves and caches.

- On Windows, open **Crackdown Launcher.exe** and select **Install**. Check all four rows, then select **Prepare files**.
- On Linux, install on a native filesystem such as ext4. In WSL use your Linux home directory because Windows mounts may lack the required atomic rename. Run `./Crackdown.sh` and choose **Install → Prepare from assets**. See `LINUX-LAUNCHER.md` for dependencies. For headless setup, run `./linux/recomplauncher.sh prepare`.

The standalone launcher checks your disc, update and both packs before installation. If an item is missing or invalid, add the supported original file to `assets/` and refresh. If multiple copies are detected, keep one in that folder. Once setup succeeds, **Install** becomes **Play**. Use **Game files** to check an existing installation.

Setup verifies each disc file and the three packages. New imports go to `assets/.installed/`. Keep this hidden folder. Failed imports leave the original inputs intact. If setup reports a damaged installation, move the incomplete folder aside, restore the original inputs and run setup again. The first setup compiles 129 files. When it finishes, use **Play** or **Play Crackdown.exe** on Windows. A repeated setup reuses a verified, unchanged module.

Before upgrading, close the game and back up your saves, settings and mods. After installing 0.1.7, run **Prepare files** on Windows or **Prepare from assets** on Linux to rebuild the game module with the matching compiler.

## Optional Judge Dredd appearance

After setup, close the game and open **Mods → Judge Dredd → Download and install** in the Windows or native Linux launcher. The launcher verifies the separate download and builds the appearance using your own game files. Keep the mod ZIP out of `assets/`. In Campaign, choose the last Agent. Select a standard Agent before disabling the mod. You can enable or disable an installed mod offline. For Direct3D through Proton, install the mod separately in the companion Windows launcher.

## Steam Deck graphics APIs (experimental)

**Native Vulkan** is the default for `Crackdown.sh`. For Direct3D 11 or 12, use the Windows build through [Proton](https://github.com/ValveSoftware/Proton). Choose one of the following setups. Native Linux and Windows keep separate saves, settings and compiled modules, even for the same profile number.

**Steam shortcut using only the Windows ZIP**

1. Extract the Windows package in Desktop Mode. Put your files in its `assets/` folder as described above.
2. Add the bundled `support/payload/python/python.exe` as a non-Steam game. Set **Start In** to the extracted Windows folder containing `assets`, `game` and `support`. Enable Proton under **Properties → Compatibility**.
3. Use these **Launch Options** for Direct3D 11. The first run prepares the game locally and can take several minutes.

```text
-B support/payload/setup_backend.py deck --renderer d3d11
```

Use `d3d12` for Direct3D 12 or `vulkan` for Windows Vulkan. Omit `--renderer d3d11` to use the Windows game's saved choice. The default is profile 7. Add `--instance 2` to use profile 2. To check a prepared installation without starting the game, append `--dry-run`.

**Linux launcher with all three choices**

See the Steam Deck section in `LINUX-LAUNCHER.md` in the Linux archive. This option requires both packages, an installed Proton tool and `umu-run`. Leave Steam compatibility forcing off for the Linux shell script.

Both Proton setups pass `--deck` to the Windows game automatically. When the selected output and the game window are both 1280×800, Direct3D 12 applies **Render scale** to the 16:9 picture. At 100%, the picture is 1280×720 with 40-pixel bars above and below. At 75%, the game renders 960×540 and scales it to the same picture area.

The Windows game checks renderer availability at launch and can fall back if startup fails. Check the active renderer in **Options → Graphics → page 3**. Launch options apply each time that shortcut runs. They leave the saved Windows renderer alone unless you switch it in game and confirm **Keep**. Physical Deck gameplay and performance still need verification.

## Skip intro

In the standalone launcher, open **Settings → Skip intro**. Turn it on to go straight to the main menu after loading. Turn it off to see the startup videos and Press Start screen. Story cutscenes still play. On Linux, choose **Apply and return**. The change takes effect on the next launch.

## Diagnostics

Normal setup and gameplay leave diagnostics off. Errors appear on screen. In the standalone launcher, open **Settings** and enable logging for the next setup or game only. Setup then writes `launcher/logs/prepare.log`. Gameplay writes to `game/logs/` on Windows or `logs/` on Linux. Keep the files private. The Play shortcut and managed launches use normal quiet mode.

## Reuse and updates

Use the D-pad or left stick in the standalone launcher. Press **A** to select and **B** to return. In **Options → Graphics**, switch pages with **LB** and **RB**. Press down past **Restore Default Settings** to reach the PC settings on the right.

**Graphics page 4** lets you set **Distant Terrain**, **Distant Cars** and **Distant NPCs** independently. **View distance** controls how far you can see. Older settings carry over. If you switch both cars and view distance to Max or leave that combination, restart the game to update the distant saloon and van models. Shadow resolution and texture sharpness are on page 5. Aspect ratio and field of view are on page 6.

In offline play, open **Cheats** from the main menu or pause menu to toggle **God Mode** and **Infinite Ammo**. These choices reset when you close the game.

For a native Steam shortcut on Linux, use `Crackdown.sh` with the launch options `--play --renderer vulkan` after setup. This checks the generated menus and repairs outdated files before starting. If the game shows only the original **Display Settings**, close it and choose **Game files → Prepare from assets**.

An existing tree with `assets/default.xex`, the disc directories, `assets/title-update/` and `assets/dlc-packages/` works in place. The standalone launchers also recognize an existing sibling `assets` tree beside the extracted package. Keep capitalization intact on Linux. Avoid placing another `assets` folder inside `game/`.

The package root contains `recomplauncher.json`. Windows uses `game/` and the bundled Python in `support/payload/python/`. The Linux runtime sits beside `Crackdown.sh` and uses system Python 3.10 or later. RecompLauncher manages catalog installations separately.

**Standalone updates.** In the 0.1.6 or refreshed 0.1.5 launcher, close the game and choose **Settings → Check for updates → Install**. The launcher downloads and verifies the full platform archive, then replaces only changed package files. It keeps your saves, settings, mods and game assets. Windows restarts the launcher automatically. Reopen it on Linux. Prepare the game files once after updating to 0.1.7.

**Manual installation.** If the launcher only shows a download link, extract the full platform package into a new writable folder. Copy your complete `assets/.installed/` folder into the new package or supply your original game files. Run setup, close the launcher and copy your saves and settings to the locations below. Keep the previous installation until you have checked your progress.

Managed Play uses instance 7 in **this installation**. Windows saves and settings live in `game/hdd7/` and `game/settings.toml`. Linux uses `hdd7/` and `settings.toml`. Preserve these when updating. RecompLauncher lists campaign saves, the local profile, achievements and settings. It excludes sign-in data and the installed DLC cache. The build contains no personal profile. Close the game before changing files or updating.

To validate the managed command without starting a game, run the appropriate command from the extracted root.

```powershell
& .\support\payload\python\python.exe -B .\support\payload\setup_backend.py --recomplauncher launch --dry-run
```

```sh
./linux/recomplauncher.sh launch --dry-run
```
