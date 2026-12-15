#pragma once
#include "gpu/state.h"

namespace crackdown {

// The water simulation uses a 128x128 texel grid on a 160-pixel pitch.
// Draws and resolves must agree through the FFT, height and both normal maps.
inline bool NativeColorTarget(const gpu::State& s) {
    constexpr uint32_t xy = 0x7FFF7FFFu;
    if (s.Reg(gpu::kRbSurfaceInfo) != 0x020000A0 || s.tiled_width || s.tiled_height ||
        s.Reg(gpu::kRbColorMask) != 0xF || s.Reg(gpu::kRbDepthControl) != 0x00708760 ||
        (s.Reg(gpu::kPaScWindowOffset) & xy) || (s.Reg(gpu::kPaScWindowScissorTl) & xy) ||
        (s.Reg(gpu::kPaScWindowScissorBr) & xy) != 0x00800080)
        return false;
    const uint32_t color = s.Reg(gpu::kRbColorInfo);
    return color == 0x00070010 || color == 0x00060000 || color == 0x00000030;
}

}  // namespace crackdown
