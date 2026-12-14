#pragma once

#include "gpu/ext.h"

namespace crackdown {

inline bool LocalLightQuad(const gpu::State& s, const gpu::DrawArgs& draw, uint32_t bytes) {
    return draw.prim == gpu::kPrimQuadList && draw.count == 4 && !draw.indices && bytes == 48 &&
           s.vs && !s.ps && !s.tiled_height && !s.tiled_width &&
           s.Reg(gpu::kRbSurfaceInfo) == 0x14000500 && s.Reg(gpu::kRbColorInfo) == 0 &&
           s.Reg(gpu::kRbDepthInfo) == 0x000102D0 && s.Reg(gpu::kRbDepthControl) == 0x00708762 &&
           (s.Reg(gpu::kRbColorControl) & 0x18) == 0;
}

// The normal pass clears its 2x RGBA8 tiles to zero, then immediately reinterprets part of
// that storage as single-sample D24FS8 for the half-size light pass. Use guest sample counts.
inline bool LocalLightDepthClear(const gpu::State& s, const gpu::Rect& r, gpu::Surface& depth, uint32_t& height) {
    const bool full = s.tile_target && s.tiled_height == 720 && r.y2 == 720;
    if (r.x1 || r.y1 || r.x2 != 1280 || (!full && r.y2 != 484 && r.y2 != 240) ||
        s.Reg(gpu::kRbSurfaceInfo) != 0x14010500 || s.Reg(gpu::kRbColorInfo) != 0 ||
        s.Reg(gpu::kRbColorMask) != 0xF || s.Reg(gpu::kRbDepthInfo) != 0x000103D0 ||
        s.Reg(gpu::kRbDepthControl) != 0x00700766)
        return false;
    // 80x16 samples per tile. The source covers [0,976) or [0,480), the alias
    // [128,256) or [128,192). Preserve the full-size depth surface starting at 976.
    depth = {128, 1, 1, 640};
    height = uint32_t(r.y2) / 2;
    return true;
}

}  // namespace crackdown
