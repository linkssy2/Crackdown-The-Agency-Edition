#pragma once

#include "city_detail.h"
#include "title_update.h"
#include "core/diag.h"
#include "core/log.h"
#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <vector>

namespace crackdown {

// Disc 825BB3B8 / TU6 82627430 emit two separate world-space billboard batches.
// Count the projected footprint in 1280x720 guest pixels before depth testing.
// In particular, a submitted quad can have zero alpha or zero area.
inline bool WorldGlow(uint32_t caller, const gpu::State& s, const gpu::DrawArgs& draw,
                      const uint8_t* vertices, uint32_t bytes, std::vector<uint8_t>&) noexcept {
    if (!CityDetailExperiment() || !diag::Perf()) return false;
    const bool query = caller == ImageValue(0x825BB908, 0x82627980);
    if (!query && caller != ImageValue(0x825BB4DC, 0x82627554)) return false;
    static thread_local unsigned passes[2]{};
    if (passes[query]++ % 120) return false;
    if (!s.vs || !s.ps || !s.consts || !vertices || !draw.streams || draw.indices || draw.start ||
        draw.base_vertex || draw.fenced || draw.prim != gpu::kPrimQuadList || !draw.count ||
        draw.count % 4 || draw.count > 4u * (query ? 512u : 3712u) || bytes != draw.count * 24 ||
        s.vs->hash != 0x0B84358AB6891FE3ull || s.vs->code.size() != 39 ||
        s.ps->hash != 0x282532274730CF23ull || s.ps->code.size() != 15 || s.vs->info.fetches.size() != 3 ||
        s.Reg(gpu::kRbDepthControl) != (query ? 0x00708772u : 0x00708742u) ||
        s.Reg(gpu::kRbBlendControl0) != 0x01060106 || s.Reg(gpu::kPaClVteCntl) != 0x43F) return false;
    for (unsigned i = 0; i < 3; ++i) {
        constexpr uint32_t offset[] = {0, 12, 16}, format[] = {0xF9, 6, 0xE5}, swizzle[] = {0xA88, 0x60A, 0xB08};
        const auto& f = draw.streams[i];
        if (f.data != vertices || f.first || f.size != bytes || f.endian != 2 ||
            f.fetch.address != offset[i] || f.fetch.stride != 24 || f.fetch.format != format[i] ||
            f.fetch.swizzle != swizzle[i]) return false;
    }
    auto read = [](const uint8_t* p) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return std::bit_cast<float>(__builtin_bswap32(v));
    };
    float matrix[4][4];
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 4; ++j) matrix[i][j] = read(s.consts + i * 16 + j * 4);
    unsigned active = 0, projected = 0, subpixel = 0, small = 0;
    float farthest = 0, smallest = 0;
    for (uint32_t offset = 0; offset < bytes; offset += 96) {
        const auto* quad = vertices + offset;
        if (!quad[12]) continue;
        ++active;
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f, minW = 1e9f;
        bool valid = true;
        for (unsigned i = 0; i < 4; ++i) {
            const auto* p = quad + 24 * i;
            const float x = read(p), y = read(p + 4), z = read(p + 8);
            auto dot = [&](const float* row) { return row[0] * x + row[1] * y + row[2] * z + row[3]; };
            const float w = dot(matrix[3]), depth = dot(matrix[2]);
            if (!(w > 0 && depth >= 0 && depth <= w && std::isfinite(w))) { valid = false; break; }
            const float px = 640.f * dot(matrix[0]) / w, py = 360.f * dot(matrix[1]) / w;
            if (!std::isfinite(px) || !std::isfinite(py)) { valid = false; break; }
            minX = std::min(minX, px);
            maxX = std::max(maxX, px);
            minY = std::min(minY, py);
            maxY = std::max(maxY, py);
            minW = std::min(minW, w);
        }
        if (!valid || minX >= 640 || maxX <= -640 || minY >= 360 || maxY <= -360) continue;
        const float size = std::max(maxX - minX, maxY - minY);
        if (!(size > 0)) continue;
        if (!projected || size < smallest) smallest = size;
        ++projected;
        subpixel += size < 1.f;
        small += size < 2.5f;
        farthest = std::max(farthest, minW);
    }
    LOGR("Crackdown glow bank=%s submitted=%u nonzero_alpha=%u in_view=%u subpixel=%u below_2_5px=%u "
         "smallest_px=%.3f farthest_w=%.1f", query ? "query" : "static", draw.count / 4, active,
         projected, subpixel, small, double(smallest), double(farthest));
    return false;
}

}  // namespace crackdown
