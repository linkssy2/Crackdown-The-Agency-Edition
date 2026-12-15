# Crackdown: The Agency Edition 0.1.2

## What changed

- **Intro and loading videos** — Fixed brief green flashes between intro clips and a flash of the previous scene behind the spinning Agency emblem.
- **Windows shutdown** — Fixed a Direct3D 12 error that could occur when closing the game with **Alt+F4** or **Quit To Desktop**.
- **Water** — Fixed a calculation that could turn the water nearly black. Waves now keep their detail when you change render scale. This also reduces horizontal bands at lower resolutions. Brightness and bloom settings are unchanged.
- **Supply point map** — The preview and travel destination now follow the row you select. Scroll with the pointer parked over the list, or use the side arrows to switch to **Boss Locations** and back, even when that list is empty.
- **Lock-on tip** — Hold the right mouse button and aim directly at a hostile character to complete the tip with free aim. No shot is needed.
- **Controller navigation** — Use the D-pad or left stick, **A** and **B** in either standalone launcher. In the game, **LB** and **RB** switch Graphics pages. Release **A** before confirming a display change. Press **B** to cancel a key assignment and stay in Controls.
- **Linux menus** — The launcher fits shorter screens and follows the focused button when scrolling. Starting through `Crackdown.sh` or RecompLauncher repairs outdated menu and traffic files. Common desktop metadata files no longer hide the PC menus.

## Install or update

**Run setup once for 0.1.2**, even if you played an earlier version. The water and video fixes require a new game module. Close the game, [back up your saves and settings](INSTALL.md#saves-and-updates) and extract the complete Windows x64 ZIP or experimental Linux x86-64 archive into a fresh writable folder. You can verify the download against `SHA256SUMS.txt`.

Supply your own supported Xbox 360 ISO or complete extracted disc, **Title Update 6**, **Free-For-All** and **Four-Play**. Allow 10 GB of free space beyond your files. Linux requires Vulkan and a native filesystem such as ext4. The platform packages include the original 64×64 application icon. All playable game content comes from your files.

Choose **Game files → Prepare files** on Windows or **Game files → Prepare from assets** on Linux, or run setup in RecompLauncher. Once setup finishes, restore your saves and settings with the game closed.

[Installation](INSTALL.md) · [Controls](../CONTROLS.md) · [Linux requirements](LINUX.md)

## Testing and credits

Windows Direct3D 12 playback showed no green flashes during the intros. All 389 frames across two spinning-emblem sequences matched the original loading video. Gameplay checks covered shoreline reflections at 960×540 and 1920×1080, supply point travel and the lock-on tip. Whether the tip stays dismissed after reloading a campaign save remains unverified.

Native Linux tests under WSL 2 covered setup, menu repair and controller navigation with software Vulkan and a virtual controller. The updated Linux host also loaded the rebuilt TU6 game module. The launcher was checked at 1280×800 and 1280×720 at 1× and 2× scale. Physical Steam Deck hardware, Proton, and video playback and shoreline gameplay on Vulkan or Direct3D 11 remain unverified.

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors. Thanks to the players who reported these issues. [Full credits and notices](CREDITS.md)
