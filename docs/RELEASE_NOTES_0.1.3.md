# Crackdown: The Agency Edition 0.1.3

## What changed

- **City performance** — Direct3D 11, Direct3D 12 and Vulkan prepare common city shaders ahead of time. All three can draw supported city scenes in a single pass and limit how much particle data they copy. Direct3D 11 and Vulkan now reuse unchanged geometry across drawing passes to reduce CPU work and GPU uploads. Direct3D 12 also reduces CPU work when drawing traffic and crowds.
- **Graphics** — Choose additional resolutions on page 1. Page 5 adds **Original 16:9**, **Match display**, **21:9**, **32:9** and a **75–125%** gameplay field of view slider. **Show frame rate** now includes frame time in milliseconds and a rolling graph.
- **Menus and subtitles** — Turning subtitles off hides active dialogue in gameplay and cutscenes. The Brightness and HUD Transparency backgrounds extend across both sliders. Graphics shows bumper hints when you use a controller. English saving messages now refer to your PC.
- **Launcher** — **Install** checks the disc, update and both packs before setup. It changes to **Play** when setup finishes. **Settings → Skip intro** skips the opening videos and title prompt while keeping story cutscenes.
- **Direct3D 11 and Vulkan** — Added high-resolution menus, improved map filtering, adjustable shadow resolution and fixes for garage signs and local lighting.
- **Steam Deck** — Native Linux uses Vulkan. You can also try Direct3D 11 or 12 with the matching Windows package through Proton. The [Linux guide](LINUX.md#steam-deck-and-controllers) covers the experimental renderer choices and separate saves.

## Install or update

**Run setup once for 0.1.3** to rebuild the game module and prepare the updated menus. Close the game, [back up your saves and settings](INSTALL.md#saves-and-updates) and extract the Windows x64 ZIP or experimental Linux x86-64 archive into a fresh writable folder. You can verify the download against `SHA256SUMS.txt`. Allow 10 GB free beyond your own files.

Put one supported Xbox 360 ISO or complete extracted disc in `assets/`. Add **Title Update 6**, **Free-For-All** and **Four-Play** as loose files or in unencrypted, single-volume ZIPs or non-solid RAR4 or RAR5 archives. Keep the disc outside the archives.

Choose **Install → Prepare files** on Windows or **Install → Prepare from assets** on Linux, or run setup in RecompLauncher. Restore your saves and settings with the game closed.

## Optional mod

After setup, open **Mods** in the Windows or native Linux launcher and choose **Download and install** for Judge Dredd. The launcher verifies the separate `Crackdown-Judge-Dredd.zip` from [this release](https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/tag/v0.1.3) and builds the appearance locally from your files. Select him at the end of **Campaign → Browse Agent Appearance Options**. See [installation and disabling](INSTALL.md#optional-mod).

## Testing and credits

We tested all three Windows renderers in Los Muertos at 2560×1440. **We recommend Direct3D 12 on Windows.** Direct3D 11 and Vulkan ran substantially slower at Max settings. If your recording shows a black screen with Vulkan in borderless mode, try windowed mode.

We checked the optional Agent in Campaign on native Linux using software Vulkan under WSL 2. Linux GPU performance, physical Steam Deck and Proton gameplay remain unverified.

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors. Thanks to everyone who reported issues and tested the port.

[Installation](INSTALL.md) · [Controls](../CONTROLS.md) · [Linux requirements](LINUX.md) · [Credits and notices](CREDITS.md)
