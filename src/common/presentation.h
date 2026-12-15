#pragma once
#include "app/app.h"
#include "hd_ui.h"
#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <bit>

namespace crackdown {

// Verify the four corners of the final Bink strip before masking the sides of
// the whole frame. An inset movie only needs the ordinary interface transform.
inline bool FullscreenMovie(const gpu::DrawArgs& a) {
    if (a.prim != gpu::kPrimTriangleStrip || a.count != 4 || !a.streams || a.start || a.base_vertex) return false;
    const auto& positions = a.streams[0];
    if (!positions.data || positions.first || positions.size != 80 || positions.endian != 2 ||
        positions.fetch.address || positions.fetch.stride != 20 || positions.fetch.format != 0xf9) return false;
    auto coordinate = [](const uint8_t* p) {
        return std::bit_cast<float>(uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]);
    };
    unsigned corners = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const auto* p = positions.data + i * 20;
        const float x = coordinate(p), y = coordinate(p + 4);
        if ((x != 0 && x != 1280) || (y != 0 && y != 720)) return false;
        corners |= 1u << ((x != 0) + 2 * (y != 0));
    }
    return corners == 15;
}

// Original Xenos shader hashes, before DXIL, DXBC or SPIR-V translation.
// Final untiled passes in frames 1749, 2526 and 46982. Some sprites share
// pixel shaders with particles, so match both stages and the composition target.
inline app::DrawPlacement DrawPlacement(const gpu::State& s, const gpu::DrawArgs& a,
                                        uint32_t width, uint32_t height) {
    using enum app::DrawPlacement;
    if (width != 1280 || height != 720 || s.tiled_height || s.tile_target || !s.vs || !s.ps ||
        s.Reg(gpu::kRbColorInfo) != 0 || (s.Reg(gpu::kRbSurfaceInfo) & 0x3fff) != 1280) return World;
    const uint64_t vs = s.vs->hash, ps = s.ps->hash;
    if (GuestUiPair(vs, ps)) return Interface;
    switch (vs) {
    case 0x4ea56773d1f3c866: // gradient panels and plain fills
        return ps == 0x74f43a574527bc0c || ps == 0x3235ab15a44bc3bb ? Interface : World;
    case 0xa42b9c6092f1f262:
        if (ps != 0x07c2420f1e1045f9) return World;
        return FullscreenMovie(a) ? FullscreenVideo : Interface;
    default: return World;
    }
}

}  // namespace crackdown
