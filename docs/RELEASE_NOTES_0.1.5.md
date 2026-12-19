# Crackdown: The Agency Edition 0.1.5

**Windows x64 · Native Linux x86-64 (experimental)**

## What changed since 0.1.3

- **Mouse controls.** Click **Standard Contrast** or **High Contrast** in Graphics, or **Off** or **On** under **Small Speaker Mode** in Audio. Hovering or scrolling over these buttons leaves your choice unchanged.
- **Offline cheats.** Open **Cheats** from the main menu or pause menu to toggle **God Mode** and **Infinite Ammo**. Both reset when you close the game.
- **Windows sign-in.** Fixed a freeze that could occur when the ReXLiveLess Guide reported a profile change during sign-in.
- **City performance.** Direct3D 12 reuses more geometry data in dense city scenes. At high frame rates, Lua can start collecting unused memory earlier to reduce interruptions during city rendering. The original world loader remains in use.
- **Incremental updates.** The standalone launcher downloads only changed or missing files. It removes obsolete package files only if they still match their original checksums. It keeps your saves, settings, mods and imported game files.

## Graphics

Open **Options → Graphics → page 4** to adjust distant scenery, cars and pedestrians separately. The controls are below **Restore Default Settings**. Use **Previous** and **Next** or the controller bumpers to switch pages.

| Setting | Choices | What changes |
| --- | --- | --- |
| Distant Terrain | Original, Extended, Max | Trees, static objects and the distant skyline |
| Distant Cars | Original, Max | Distant traffic models |
| Distant NPCs | Original, Max | Distant pedestrians and character models |
| View distance | Original, 1.5×, Max | Overall visibility range |

Choose **Apply** to save. If prompted, restart the game to finish changing the distant saloon and van models. Those models load at startup when both Distant Cars and View distance are set to Max.

Your previous Distant LOD choice carries over. Max enables all three detail settings. Extended keeps extended terrain and original cars and NPCs. Original keeps all three at Original.

Shadow resolution and texture sharpness are on **page 5**. Aspect ratio and field of view are on **page 6**.

## New installation

Extract one archive to a new writable folder. Allow 10 GB of free space for setup. Put your own supported Xbox 360 ISO or extracted disc folder, **Title Update 6**, **Free-For-All** and **Four-Play** in `assets/`. The downloads exclude game content.

| Platform | Download | Start setup |
| --- | --- | --- |
| Windows x64 | `Crackdown-The-Agency-Edition-0.1.5-Windows.zip` | Open `Crackdown Launcher.exe` and select **Install → Prepare files**. |
| Linux x86-64 | `Crackdown-The-Agency-Edition-0.1.5-Linux-experimental.tar.gz` | Extract on a native Linux filesystem. Run `./Crackdown.sh` and select **Install → Prepare from assets**. |

Choose **Play** when setup finishes. Native Linux uses Vulkan. See `LINUX-LAUNCHER.md` in the Linux archive for dependencies. Linux hardware performance, Steam Deck and Proton gameplay remain unverified for this version.

## Updating an existing installation

Close the game and back up your saves, settings and mods first. The updater installs the latest published stable version.

- **Standalone 0.1.3 or earlier.** Close the launcher and extract `Crackdown-Update.zip` into the installation root. Run `Crackdown-Update\Update Windows.cmd` on Windows or `sh "Crackdown-Update/Update Linux.sh"` on Linux.
- **Standalone with built-in updates.** Choose **Settings → Check for updates** and select **Install** when offered.
- **RecompLauncher.** Update through the catalog and run setup again.

After a standalone update, reopen the launcher and use **Game files** to prepare the game module before playing. If you already have a 0.1.5 preview, extract the full archive into a fresh folder. The updater only installs newer version numbers.

## Optional mod

Judge Dredd ships separately. After setup, choose **Mods → Download and install** when the matching release is available online. Select him under **Campaign → Browse Agent Appearance Options**.

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors.
