#pragma once
#include "gpu/state.h"

namespace crackdown {

// Both captured shadow cascades use a 1024-pixel viewport on a 1040-pixel
// pitch. Guest resolve and texture bases vary between scenes.
inline uint32_t ShadowMapSide(const gpu::State& s) {
    if (s.Reg(gpu::kRbSurfaceInfo) != 0x10000410 || s.Reg(gpu::kRbDepthInfo) != 0 ||
        s.Reg(gpu::kRbColorMask) != 0 || s.Reg(gpu::kRbDepthControl) != 0x00708736 ||
        (s.Reg(gpu::kPaScWindowScissorBr) & 0x7FFF7FFFu) != 0x04000400 || s.tiled_width || s.tiled_height)
        return 0;
    return 1024;
}
}
