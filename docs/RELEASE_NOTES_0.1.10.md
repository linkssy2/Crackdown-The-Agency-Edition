## What’s changed in 0.1.10

- **Play without DLC.** You need your own Xbox 360 disc or extracted game files and Title Update 6. You can add Free-For-All, Four-Play or both at any time. Open **DLC** in the launcher to install, verify or repair each pack.
- **Judge Dredd** uses the original Agent 11 model from either Free-For-All or Four-Play. You only need one of the two packs.
- **Improved ledge grabs at high frame rates.** The Agent now moves toward the ledge in time with the grab animation. This fixes a case where the Agent briefly clipped into a wall while pulling up. The original timing at 30 FPS is unchanged.
- **More reliable standalone updates.** The launcher checks GitHub and GitLab for the newest stable version. On Windows, an interrupted download can retry on the other host when the version, filename, size and SHA-256 all match.
- **RecompLauncher Easy Setup** accepts either pack or neither. Leave the optional fields blank to keep any packs you already installed.

## Installing

Choose the **Windows ZIP** or the **Linux AppImage**. The **Source ZIP** is for developers. Supply your own game and Title Update 6. The downloads contain no disc files, title update or DLC.

- On Windows, extract the full ZIP to a writable folder and open **Crackdown Launcher.exe**. Put your ISO or extracted disc folder and the update in `assets/`. Choose **Install → Prepare files**.
- On native Linux, make the AppImage executable and run it. Put the same inputs in `~/.local/share/Crackdown/assets/` or your configured data directory. Choose **Install → Prepare from assets**.

For Judge Dredd, install either pack and choose **Mods → Download and install**.

## Updating

Close the game and back up your saves, settings and mods. Keep your installed game files.

- **Windows** — Choose **Settings → Check for updates → Install**. If your old launcher cannot reach its release host, download the Windows ZIP manually.
- **Linux** — Replace the AppImage, make it executable and keep the same data directory.
- **RecompLauncher** — Update through the manager, run Easy Setup and restore your backups.

After a standalone update, open **Game files** and run **Prepare files** on Windows or **Prepare from assets** on Linux once to rebuild the game module for 0.1.10.
