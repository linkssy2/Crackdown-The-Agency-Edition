# Crackdown: The Agency Edition 0.1.0

The first Agency Edition build brings the original *Crackdown* to Windows x64 and experimental native Linux x86-64. Built with **[Xbox360XEXRecomp](https://github.com/TGP482/Xbox360XEXRecomp)** by **TGP482 and contributors**.

**[Installation](INSTALL.md)** · **[Controls](../CONTROLS.md)** · **[Linux requirements](LINUX.md)** · **[Credits](CREDITS.md)**

## Get started

Supply your own supported Xbox 360 ISO or complete extracted disc, **Title Update 6**, **Free-For-All** and **Four-Play**. Unpack the three raw packages and put them in `assets/` alongside the ISO. Run **Game files** in the standalone launcher or select the files in RecompLauncher. Allow at least 10 GB beyond your inputs. Linux setup needs a native filesystem such as ext4.

| Download | File |
| --- | --- |
| Windows | `Crackdown-The-Agency-Edition-0.1.0-Windows.zip` |
| Linux (experimental) | `Crackdown-The-Agency-Edition-0.1.0-Linux-experimental.tar.gz` |
| Reviewed source snapshot | `Crackdown-The-Agency-Edition-0.1.0-Source.zip` |

Verify the archives against `SHA256SUMS.txt`. For source, use the named **Source.zip** attachment. GitHub’s automatically generated source archives contain the project page and documentation.

## Highlights

- Set up and play from the PC launcher or use the included RecompLauncher manifest.
- Rebind keyboard and mouse controls, aim freely and navigate menus with the mouse.
- Adjust frame limits, draw distance, detail levels and shadow settings. Use Direct3D 12 by default on Windows, with Direct3D 11 and Vulkan alternatives. Linux uses Vulkan.
- Choose the optional HD interface for menus, prompts, the minimap, compass and reticle. Audio options include 7.1 output.
- Play Campaign, Time Trials, Street Racing and Keys to the City. Both required DLC packs load automatically.
- Press **F10** to open the RexLiveless Guide. Check for stable releases manually in the standalone launcher. Diagnostics stay off unless enabled for a session.

## Verification and limits

- Fresh Windows and Linux installations each verified 197 disc files and all three packages, compiled the game locally and reached the solo Campaign garage. The 41 Free-For-All files and six Four-Play files matched across systems. Earlier RecompLauncher tests also covered selected races and Keys to the City vehicles. A complete Campaign and every DLC activity have yet to be tested.
- Linux testing used a native executable under WSL 2 with X11 and software Vulkan. Physical Linux GPU performance, Proton, Steam Deck and physical surround output are unverified. Some visual options require Direct3D 12. Frame rates depend on the scene, hardware, driver and settings.
- Local two-client co-op tests used a test directory. Guide sign-in can succeed while the game reports an Xbox Live warning. Public matchmaking and internet co-op remain unverified. Player voice chat is unavailable.
- Back up saves and settings before replacing an installation. An update check displays a link when a newer stable release is available. Downloads and installation are manual.

The platform archives include the original 64×64 application icon, project-created presentation materials and Guide resources. They exclude the game disc, update, DLC, generated game code, precompiled title modules, personal settings, saves and diagnostic output. The source snapshot requires additional development dependencies and your own game inputs. A full rebuild from the snapshot alone has not been verified.
