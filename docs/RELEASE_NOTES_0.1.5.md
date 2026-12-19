# Crackdown: The Agency Edition 0.1.5

**Windows x64 · Native Linux x86-64 (experimental)**

## What changed since 0.1.3

- **Mouse controls.** Click **Standard Contrast** or **High Contrast** in Graphics, or **Off** or **On** under **Small Speaker Mode** in Audio. Hovering or scrolling over these buttons leaves your choice unchanged.
- **Offline cheats.** Open **Cheats** from the main menu or pause menu to toggle **God Mode** and **Infinite Ammo**. Both reset when you close the game.
- **Windows sign-in.** Fixed a freeze that could occur when the ReXLiveLess Guide reported a profile change during sign-in.
- **City performance.** Direct3D 12 reuses more geometry data in dense city scenes. At high frame rates, Lua can start collecting unused memory earlier to reduce interruptions during city rendering. The original world loader remains in use.
- **Launcher.** Use **Settings → Check for updates** and choose **Install** to download a newer release directly. The launcher can now use the full platform archive and keep unchanged files in place. **Mods → Download and install** uses the original Judge Dredd package.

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

**Upgrading from 0.1.3?** The old launcher shows a link. You can [update in place with the helper in the Source ZIP](https://github.com/linkssy2/Crackdown-The-Agency-Edition/blob/main/docs/INSTALL.md#upgrade-in-place) or [install the full build in a fresh folder](https://github.com/linkssy2/Crackdown-The-Agency-Edition/blob/main/docs/INSTALL.md#manual-installation). Back up saves, settings and mods first. Run setup after updating to rebuild the game module.

**Already on 0.1.5?** If you downloaded it before the launcher refresh, use the current platform package in a new folder to get the new updater and mod download link. The version number is unchanged.

**RecompLauncher** manages catalog installations separately. Update through the catalog and run setup again.

## Optional mod

After setup, choose **Mods → Download and install**. The launcher downloads and verifies the original Judge Dredd package from v0.1.3. Select him under **Campaign → Browse Agent Appearance Options**. If an earlier 0.1.5 download cannot install or repair the mod, use the refreshed platform package above.

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors.
