#pragma once

#include "gpu/compiler.h"
#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <cstdint>
#include <cstring>

namespace crackdown {

// The Agency garage draws the raised numbers and chevrons before the illuminated
// panels behind them. Both use the blended pass with depth writes disabled.
inline bool GarageSignDepth(const gpu::State& s, const gpu::DrawArgs& a) {
    if (a.count != 1086 || a.prim != gpu::kPrimTriangleStrip || !a.indices || a.index32 ||
        a.index_endian != 1 || a.base_vertex || !a.streams || !s.vs || s.vs->info.fetches.size() != 4 ||
        !s.ps || s.ps->info.textures.size() != 3 || !s.fetch || !s.consts ||
        s.Reg(gpu::kRbSurfaceInfo) != 0x14010500 || s.Reg(gpu::kRbColorInfo) != 0 ||
        s.Reg(gpu::kRbDepthInfo) != 0x000103D0 || s.Reg(gpu::kRbColorMask) != 0xF ||
        s.Reg(gpu::kRbDepthControl) != 0x00708763 || s.Reg(gpu::kRbBlendControl0) != 0x07060706 ||
        s.Reg(gpu::kRbColorControl) != 0xAA000004) return false;

    // PS 5ecafa8992405264 outputs min(t0.a * t1.a, saturate(c2.w)). Both
    // samples use the same opaque 128x128 BC1 texture. Preserve any fade.
    const auto& textures = s.ps->info.textures;
    if (textures[0].fetch >= 32 || textures[1].fetch >= 32) return false;
    const auto* t0 = s.fetch + 24 * textures[0].fetch;
    const auto* t1 = s.fetch + 24 * textures[1].fetch;
    auto be32 = [](const uint8_t* p) {
        uint32_t word;
        std::memcpy(&word, p, sizeof(word));
        return __builtin_bswap32(word);
    };
    if (be32(s.consts + (256 + 2) * 16 + 12) != 0x3F800000 || std::memcmp(t0, t1, 24) ||
        (be32(t0 + 4) & 0xFFF) != 0x52 || be32(t0 + 8) != 0x000FE07F) return false;

    // D04_B008 model 97, IB 98 and VB 60. Match the entire index stream
    // and vertex 1's position/normal, independent of streaming addresses.
    const auto& v = a.streams[0];
    return v.data && v.endian == 2 && !v.fetch.address && v.fetch.stride == 24 &&
           v.fetch.format == 0xF9 && v.first <= 24 && v.size >= 1509 * 24 &&
           gpu::Hash64(v.data + (24 - v.first), 16) == 0x6C029ABE27942B82ull &&
           gpu::Hash64(a.indices, a.count * 2) == 0xD5891F11E131C7ACull;
}

}  // namespace crackdown
