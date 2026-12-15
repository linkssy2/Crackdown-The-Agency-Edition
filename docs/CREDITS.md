# Crackdown: The Agency Edition · Credits

**Special thanks to [TGP482](https://github.com/TGP482) and the [Xbox360XEXRecomp contributors](https://github.com/TGP482/Xbox360XEXRecomp).** Their work translates Xbox 360 PowerPC code and provides the runtime at the heart of both PC versions. The Agency Edition builds on [revision 7fb6bdc](https://github.com/TGP482/Xbox360XEXRecomp/tree/7fb6bdcfbfb565ad6cb2b32502490a24165710a4) with changes for Crackdown. TGP482’s [Saints Row project](https://github.com/TGP482/SaintsRow-XEXRecomp) also informed the rendering work.

## Game and PC edition

- **Realtime Worlds** created *Crackdown*. **Microsoft Game Studios** published the original Xbox 360 game in 2007. This unofficial project is independent of the original developers and publisher. The title, trademarks and original artwork belong to their respective owners.
- **[linkssy2](https://github.com/linkssy2)** led The Agency Edition, including PC integration, tuning and playtesting. Thanks to the players and testers who reported issues and helped verify fixes.
- **[Condemned 2: Bloodshot, Bloodier Edition](https://github.com/linkssy2/Condemned-2-Bloodshot-Bloodier-Edition) contributors** provided the starting point for disc setup, the launcher, XEXRecomp integration, display gamma, frame display and Guide integration. Adapted code retains the Bloodier Edition MIT notice.
- **[RecompLauncher](https://recomplauncher.com/) contributors** provided the launcher, manifest format and tools for managed installation and play.
- **OpenAI Codex** assisted with engineering, testing and documentation. **OpenAI ImageGen** assisted with the optional HD interface materials.

## Game research and tools

- **Jerrod (Unowa001)** and the [Pacific City Recompiled project](https://github.com/pacific-city-recompiled/crackdown-recomp) provided the [XUI format tools](https://github.com/pacific-city-recompiled/crackdown-recomp/tree/58c01dbfc7bc3b9f07524c8e07bb7a0ca730a756/tools/xui) used to prepare menu files, along with [frame timing research](https://github.com/pacific-city-recompiled/crackdown-recomp/blob/58c01dbfc7bc3b9f07524c8e07bb7a0ca730a756/docs/60fps-audit.md). The tools retain their BSD 3-Clause notice.
- **Ben Vanik, Triang3l and the [Xenia contributors](https://github.com/xenia-project/xenia)** documented Xenos shaders, vertex addressing, texture sampling, pixel coordinates, gamma and VMX128 instructions. Their research and test vectors helped correct rendering and packed normals. The Xenia BSD 3-Clause notice accompanies the work.
- **heel, has207** and contributors to [Xenia Edge](https://github.com/has207/xenia-edge) and [has207’s FFmpeg work](https://github.com/has207/FFmpeg) helped explain XMA playback and provided a decoder for comparison.
- **ThirteenAG and [FusionFix contributors](https://github.com/ThirteenAG/GTAIV.EFLC.FusionFix)** and **Crytek’s [CRYENGINE documentation](https://www.cryengine.com/docs/static/engines/cryengine-3/categories/1638401/pages/1605651)** informed the display gamma research.
- Additional technical references came from **[saulob](https://github.com/saulob/crackdown-xbox360-recompiled)**, **GaetanVigner** and contributors to [Any360](https://github.com/GaetanVigner/Any360) and [CrackdownRewrite](https://github.com/GaetanVigner/CrackdownRewrite), and **doitsujin** and the [DXVK contributors](https://github.com/doitsujin/dxvk).

## Guide and online client

The Guide uses the work of **[SolarCookies and the RexLiveless contributors](https://github.com/SolarCookies/RexLiveless)** and **[masterspike52 and contributors](https://github.com/masterspike52/RexLiveless/tree/444ef71ba3ee906526e7b96a5f442ceb1a7836fc)**. The project owner confirmed permission for this integration. The permission applies to The Agency Edition. Individual components retain their own notices.

- Microsoft’s Selawik typefaces use the SIL Open Font License 1.1.
- [Kenney](https://kenney.nl/assets/input-prompts) supplied the CC0 Input Prompts. [u/EKAJ13](https://www.reddit.com/r/xboxone/comments/6fovrc/ive_been_recreating_some_of_the_old_xbox_360/) recreated the default gamerpics.
- Thanks to Niels Lohmann and the [JSON for Modern C++ contributors](https://github.com/nlohmann/json), and Sean Barrett and the [stb contributors](https://github.com/nothings/stb).

## Runtime and build tools

| Area | Projects and contributors |
| --- | --- |
| Platform and interface | Sam Lantinga and [SDL](https://github.com/libsdl-org/SDL), Omar Cornut and [Dear ImGui](https://github.com/ocornut/imgui), Mark Gillard and [toml++](https://github.com/marzer/tomlplusplus), Microsoft .NET and WPF, GTK, PyGObject and librsvg |
| Graphics | Khronos and the [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers), Microsoft DirectX and [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler), the [vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) header contributors, libpng, Mesa and LLVMpipe |
| Audio and video | [FFmpeg](https://ffmpeg.org/) contributors, [BtbN](https://github.com/BtbN/FFmpeg-Builds) for Windows shared builds, Ethan Lee and the [FAudio contributors](https://github.com/FNA-XNA/FAudio), Sam Lantinga and the [SDL2 contributors](https://github.com/libsdl-org/SDL), Sean Barrett and the [stb contributors](https://github.com/nothings/stb) |
| Compilation and setup | [LLVM, Clang and LLD](https://llvm.org/), Microsoft Visual C++ and Windows SDK, Python Software Foundation and CPython contributors, CMake, Ninja, OpenSSL and curl |
| RAR archive support | Tim Kientzle and the [libarchive](https://github.com/libarchive/libarchive) contributors. Both platform packages include libarchive 3.8.11 and its notice. |

See the notices in `support/licenses/` on Windows and `licenses/` on Linux, along with the license files beside individual tools and source components. Each upstream project retains its own terms. References acknowledge technical contributions and do not imply endorsement.
