#pragma once

namespace crackdown {
// Selected once in Loaded(), before guest threads start. Offline base fixtures keep disc offsets.
inline bool tu6 = false;
inline unsigned ImageValue(unsigned disc, unsigned update) { return tu6 ? update : disc; }
// TU6 822341D0 returns the manager whose scene stack 8269BFC0 reads at +40/+44.
inline unsigned SceneManagerSlot() { return ImageValue(0x835D47B0, 0x835FC088); }
}  // namespace crackdown
