# Crackdown: The Agency Edition

Download 0.1.10 from [GitHub](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.10) or [GitLab](https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/releases/v0.1.10). Older standalone clients may require a manual update when a release changes hosts. This standalone launcher checks GitHub and GitLab for the newest stable release. Windows retries an interrupted download on the other host only when both copies have the same version, filename, size and SHA-256. On Linux, choose **Settings → Check for updates** and open the release link to replace the AppImage. Back up saves and settings first.

Choose RecompLauncher or the standalone launcher. On Windows, extract the complete ZIP. On Linux, make the AppImage executable. Setup builds the TU6 game module with XEXRecomp and prepares menus and traffic locally.

## First run

The Windows and Linux launchers use the original Pacific City backdrop, logo and menu controls when they find the verified menu archive in your ISO, extracted disc or installed copy. Put the ISO or extracted files in the active `assets/` folder. The launcher refreshes while open. If the artwork is unavailable, the built-in launcher still offers setup. Menu artwork stays in memory. Setup checks all game files separately.

You need one Xbox 360 ISO or an extracted disc folder containing `default.xex`. Keep the disc outside the archives. Put **Title Update 6** and any optional packs you want in `assets/` in any mix of loose files, ZIPs and RARs. Use unencrypted, single-volume archives containing the actual package files. Subfolders inside an archive are fine. The bundled reader supports non-solid RAR4 and RAR5 archives.

In RecompLauncher, select the ISO or extracted disc folder in Easy Setup. Select the raw Title Update 6 file or put it in the managed `assets/` folder or disc folder as a loose file, ZIP or RAR. Leave both DLC selectors blank for the base game. Select a raw pack file to add it. Blank selections preserve installed packs.

| Input | File |
| --- | --- |
| Title Update 6 (required) | `TU_16L61US_0000004000000.00000000001G1` |
| Free-For-All (optional) | `AA10729E62721B4EAF674486684E31CD9B94AC4F4D` |
| Four-Play (optional) | `E4DDBC100F97B6954B84E82ED807E79B5A4314C04D` |

For standalone setup, put the ISO or a single extracted game folder alongside the packages in `assets/`. Allow 10 GB of free space for setup, plus room for saves and caches.

- On Windows, open **Crackdown Launcher.exe** and select **Install**. Check the disc and update, then select **Prepare files**.
- On Linux, use the AppImage on a native filesystem such as ext4. Put the inputs in `~/.local/share/Crackdown/assets/` unless you use a custom XDG data home. Open the AppImage and choose **Install → Prepare from assets**. For headless setup run the AppImage with `prepare`.

The standalone launcher checks your disc and update before installation. If an item is missing or invalid, add the supported original file to `assets/` and refresh. If multiple copies are detected, keep one in that folder. Once setup succeeds, **Install** becomes **Play**. Use **Game files** to check an existing installation.

To add Free-For-All or Four-Play later, close the game, put your files in `assets/` and open **DLC** in the standalone launcher. Install, verify or repair each pack separately. The optional Judge Dredd mod needs Agent 11, which is included in either pack.

Setup verifies each disc file and Title Update 6. New imports go to `assets/.installed/`. Keep this hidden folder. Failed imports leave the original inputs intact. If setup reports a damaged installation, move the incomplete folder aside, restore the original inputs and run setup again. The first setup compiles 129 files. When it finishes, use **Play** or **Play Crackdown.exe** on Windows. A repeated setup reuses a verified, unchanged module.

Before upgrading, close the game and back up your saves, settings and mods. After installing 0.1.10, run **Prepare files** on Windows or **Prepare from assets** on Linux to rebuild the game module with the matching compiler.

## Optional Judge Dredd appearance

After setup, close the game and open **Mods → Judge Dredd → Download and install** in the Windows or native Linux launcher. The launcher verifies the separate download and builds the appearance using your own game files. Keep the mod ZIP out of `assets/`. In Campaign, choose the last Agent. Select a standard Agent before disabling the mod. You can enable or disable an installed mod offline. For Direct3D through Proton, install the mod separately in the companion Windows launcher.

## Steam Deck graphics APIs (experimental)

At 1280×800 in widescreen mode, the native Steam Deck build fits the game into a 1280×720 area. Use 100% render scale for that resolution.

**Native Vulkan** runs in the AppImage and in managed Linux installs. For Direct3D 11 or 12, use the Windows build through [Proton](https://github.com/ValveSoftware/Proton). Choose one of the following setups. Native Linux and Windows keep separate saves, settings and compiled modules, even for the same profile number.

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

**RecompLauncher** manages its own updates. Use its backup feature before replacing the old package. Setup retains the game files in `{data}/assets/.installed/`. Play opens the game directly using instance 7. After setup, restore the four backup entries in order (campaign saves, local profile, achievements and settings). Confirm your progress before deleting any backup. RecompLauncher uses `{data}/hdd7/` and `{data}/settings.toml`. It excludes account data, caches and game files from the save list.

**Windows standalone** users on 0.1.7, 0.1.6 or the refreshed 0.1.5 can choose **Settings → Check for updates → Install** after publication. The launcher verifies the full Windows ZIP, replaces changed files and restarts. Select **Prepare files** once after updating. Standalone saves and settings remain in `game/hdd7/` and `game/settings.toml`.

### Moving from Linux 0.1.7

The 0.1.7 Linux updater expects a tarball. Download the AppImage manually. Close the game and keep the old folder as a backup. The standalone AppImage stores data in `$XDG_DATA_HOME/Crackdown` or, by default, `~/.local/share/Crackdown`.

1. Create the new data directory on a writable native Linux filesystem. Copy your old `assets/.installed` into its `assets/` directory, including the leading dot. If you used a separate disc folder, select it again during setup.
2. Copy your `hdd` and numbered `hdd2` through `hdd8` folders, `settings.toml`, `linux-launcher.json` and any installed `mods/` into the data directory. Copy only what exists and back up any conflicts first.
3. Make the AppImage executable and open it. Run **Prepare from assets** once to rebuild the matching game module. Verify your profile and progress before removing the old installation. Future manual updates can replace the AppImage while retaining the data directory.
