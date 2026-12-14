# Crackdown: The Agency Edition 0.1.1

## What changed

- **Campaign difficulty** — Click the arrows beside the difficulty or scroll over the row to switch between Tough, Ruthless and Psychotic.
- **Agent selection** — Click a neighboring portrait or an arrow, or scroll over the portraits. Hovering keeps your current agent selected. Clicks now follow the visible frame, including its lower edge.
- **Solo driving** — The camera holds your viewing angle when you stop moving the mouse. **Options → Controls → Vehicle camera auto-center** defaults to **Off**. Set it to **On** and choose **Apply** to restore automatic centering.
- **Linux audio** — The package now includes FAudio, SDL2 and stb. This fixes the missing `libFAudio.so.0` startup error reported in [issue #1](https://github.com/linkssy2/Crackdown-The-Agency-Edition/issues/1).

## Install or update

Close the game and [back up your saves and settings](INSTALL.md#saves-and-updates). Extract the Windows x64 ZIP or experimental Linux x86-64 archive into a fresh writable folder. You can verify the download against `SHA256SUMS.txt`.

Supply your own supported Xbox 360 ISO or complete extracted disc, **Title Update 6**, **Free-For-All** and **Four-Play**. Allow 10 GB of free space beyond your files. Linux requires Vulkan and a native filesystem such as ext4.

**Run setup once for 0.1.1**, even if you played 0.1.0. Choose **Game files → Prepare files** on Windows or **Game files → Prepare from assets** on Linux, or run setup in RecompLauncher. This rebuilds the 29-row Controls menu. Replacing just the executables can leave the old menu in place.

[Installation](INSTALL.md) · [Controls](../CONTROLS.md) · [Linux requirements](LINUX.md)

## Testing and credits

Both builds reached solo Campaign. Mouse clicks and scrolling selected all three difficulties and moved through agent portraits one at a time. Windows saved both vehicle camera settings. In a Linux driving test, the camera returned behind the Agency Supercar with auto-center **On** and held its side view while driving with auto-center **Off**.

In an isolated Ubuntu 22.04 environment under WSL 2 without system FAudio, SDL2 or stb, the Linux build loaded the bundled libraries and produced audio data. This check used software Vulkan and a virtual audio device. Physical Linux hardware, Steam Deck and Proton remain unverified.

Built with [Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 and contributors. Thanks to Ethan Lee and the [FAudio contributors](https://github.com/FNA-XNA/FAudio), and to the players who reported these issues. [Full credits and notices](CREDITS.md)
