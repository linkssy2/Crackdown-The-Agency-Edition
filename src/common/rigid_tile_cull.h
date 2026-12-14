#pragma once

#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

// Only suppress rasterization, after the ordinary bindings and upload writes. The caller
// excludes capture, queries, extensions and layered rendering. No guest pointers survive.
inline bool OutsideRigidTile(const gpu::State& s, const gpu::DrawArgs& a, const gpu::DrawConstants& c,
                             uint32_t min, uint32_t max) {
    // F3 variant 9da7f3e0ffbfc0c1, normal prepass. Only test the lower 240-row view.
    if (!s.tile_target || s.tiled_height != 240 || s.tiled_width != 1280 ||
        !s.vs || s.vs->hash != 0x05FD6D27D0E1986Eull || s.vs->code.size() != 78 ||
        !s.ps || s.ps->hash != 0x4343E40152967012ull || s.ps->code.size() != 18 ||
        !a.snapshot || a.fenced || !a.indices || a.index32 || a.count < 3 || !a.streams ||
        a.prim != gpu::kPrimTriangleStrip || !(s.Reg(gpu::kPaSuScModeCntl) & (1u << 21)) ||
        min > max || max >= 0xffff || max-min >= 192 || min != a.index_min16 || max != a.index_max16 ||
        a.base_vertex || c.base_vertex || c.vtx_fmt != 4 || !s.consts || !s.bools || !(s.bools[3] & 1) ||
        !(c.ndc_scale[1] > 0 && c.ndc_scale[1] <= 4 && c.ndc_offset[1] >= 1 && c.ndc_offset[1] <= 3) ||
        !(c.vpos_scale > 0 && c.vpos_scale <= 1)) return false;
    const auto& info = s.vs->info;
    if (info.unknown || info.memexport || info.fetch_anywhere || info.fetches.size() != 2 ||
        !info.textures.empty() || s.ps->info.unknown || s.ps->info.memexport ||
        (info.constants[0] & 0x303u) != 0x303u || !(info.constants[1] >> 63)) return false;
    const auto& xyz = a.streams[0];
    const unsigned stride = xyz.fetch.stride;
    if (!xyz.data || xyz.endian != 2 || xyz.fetch.format != 0xf9 || xyz.fetch.swizzle != 0xa88 ||
        xyz.fetch.address || (stride != 28 && stride != 36) || min*stride < xyz.first ||
        (max+1)*stride > xyz.size) return false;
    auto load = [](const uint8_t* p) {
        uint32_t word;
        std::memcpy(&word, p, sizeof(word));
        word = __builtin_bswap32(word);
        // xmul flushes denormals. Reject on the raw bits, independent of host DAZ/FTZ.
        const uint32_t magnitude = word & 0x7fffffff;
        if ((magnitude && magnitude < 0x00800000) || magnitude >= 0x7f800000)
            return std::numeric_limits<float>::quiet_NaN();
        return std::bit_cast<float>(word);
    };
    auto reg = [&](unsigned r, unsigned j) { return load(s.consts + 16*r + 4*j); };
    if (reg(255,0) != 0 || reg(255,1) != 1 ||
        reg(19,0) != 0 || reg(19,1) != 0 || reg(19,2) != 0 || reg(19,3) != 1) return false;

    // Enclose even the unused positions between the exact strip bounds. Abort on invalid
    // data and limit the scan above so sparse city buffers never become a second big read.
    struct Range { double lo, hi; };
    Range object[3]{{1e6,-1e6},{1e6,-1e6},{1e6,-1e6}};
    auto p = xyz.data + (min * stride - xyz.first);
    for (uint32_t i=min; i<=max; ++i, p+=stride) {
        for (unsigned j=0; j<3; ++j) {
            const double v = load(p + j*4);
            if (!(std::abs(v) <= 1e6)) return false;
            object[j].lo = std::min(object[j].lo,v);
            object[j].hi = std::max(object[j].hi,v);
        }
    }
    // The two HLSL swizzles cancel. The position branch is M[16..19] * (xyz,1),
    // then projection rows 1 and 3. Pad each dot outward for four binary32 products
    // and three additions in any order, including fused rounding and flushed subnormals.
    auto project = [&](unsigned row, const Range* v) -> Range {
        double lo = reg(row,3), hi = lo, magnitude = std::abs(lo);
        if (!(magnitude <= 1e6)) return {-1e30,1e30};
        for (unsigned i=0; i<3; ++i) {
            const double coeff = reg(row,i);
            if (!(std::abs(coeff) <= 1e6)) return {-1e30,1e30};
            const double a = coeff*v[i].lo, b = coeff*v[i].hi;
            lo += std::min(a,b);
            hi += std::max(a,b);
            magnitude += std::max(std::abs(a),std::abs(b));
        }
        if (!(magnitude <= 1e12)) return {-1e30,1e30};
        const double error = 8*std::numeric_limits<float>::epsilon()*magnitude + 1e-30;
        return {lo-error, hi+error};
    };
    const Range world[]{project(16,object), project(17,object), project(18,object)};
    for (auto r : world) if (r.lo < -1e12 || r.hi > 1e12) return false;
    const Range y = project(1,world), w = project(3,world);
    if (!(w.lo >= 1 && w.hi <= 1e12 && y.lo >= -1e12 && y.hi <= 1e12)) return false;
    const double aY = c.ndc_scale[1]*y.lo, bY = c.ndc_offset[1]*w.lo;
    const double error = 4*std::numeric_limits<float>::epsilon()*(std::abs(aY)+std::abs(bY)) + 1e-30;
    // Strict homogeneous half-space for the entire primitive, with six extra guest
    // rows of guard beyond the lower viewport's top, already localized at row 480.
    return aY+bY-error > 1.05*w.hi;
}
