#pragma once

#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <bit>
#include <cmath>

namespace crackdown {

// Validate the upper half-resolution passes before changing any worker-owned state.
inline bool WorldLighting(const gpu::State& s, gpu::State* kept, uint8_t* kept_consts, bool downsample) {
    using namespace gpu;
    if (!s.vs || !s.ps || s.tile_target || s.tiled_width || s.tiled_height ||
        s.Reg(kRbSurfaceInfo) != 0x0a000280 || s.Reg(kRbColorInfo) || s.Reg(kRbDepthInfo) != 0x00010080 ||
        s.Reg(kRbDepthControl) != (downsample ? 0x00700766u : 0x00700762u) ||
        s.Reg(kRbBlendControl0) != (downsample ? 0x00010001u : 0x07000701u) ||
        s.Reg(kPaScWindowOffset) || s.Reg(kPaScWindowScissorTl) ||
        s.Reg(kPaScWindowScissorBr) != (640u | 242u << 16) ||
        s.RegF(kPaClVportXScale) != 320 || s.RegF(kPaClVportXScale + 1) != 320 ||
        s.RegF(kPaClVportXScale + 2) != -121 || s.RegF(kPaClVportXScale + 3) != 121 ||
        s.Reg(kPaClVteCntl) != (downsample ? 0x400u : 0x43fu)) return false;
    auto shaders = [&](uint64_t vs, size_t v, uint64_t ps, size_t p) {
        return s.vs->hash == vs && s.vs->code.size() == v && s.ps->hash == ps && s.ps->code.size() == p;
    };
    if (downsample) {
        if (!shaders(0xa42b9c6092f1f262ull, 24, 0x9aaf310cea2e40e0ull, 21)) return false;
    } else {
        if (!shaders(0xe14be20ed833f3d4ull, 384, 0x77021940e0283258ull, 81) &&
            !shaders(0x3f5b96e126f5ee6aull, 162, 0xcceebba939dc1318ull, 51)) return false;
        constexpr uint64_t required = (1ull << (21 / 2)) | (1ull << (35 / 2)) | (1ull << (36 / 2));
        if ((s.vs->info.constants[0] & required) != required || !s.consts || (kept && !kept_consts)) return false;
        auto read = [&](unsigned reg, unsigned component) {
            uint32_t v;
            std::memcpy(&v, s.consts + reg * 16 + component * 4, sizeof(v));
            return std::bit_cast<float>(__builtin_bswap32(v));
        };
        // Both VS variants crop clip Y via c36 and sample depth and normals via c21 and c35.
        const float bias = read(21, 3);
        if (std::memcmp(s.consts + 21 * 16, s.consts + 35 * 16, 16) ||
            read(21, 0) != 0 || read(21, 2) != 0 || !(std::abs(bias - .740728f) < .000001f) ||
            !(std::abs(read(21, 1) + 180.f / 242) < .000001f) ||
            !(std::abs(read(36, 0) - 360.f / 242) < .00001f) || read(36, 1) != 0) return false;
        if (kept) {
            auto write = [&](unsigned reg, unsigned component, float f) {
                const uint32_t v = __builtin_bswap32(std::bit_cast<uint32_t>(f));
                std::memcpy(kept_consts + reg * 16 + component * 4, &v, sizeof(v));
            };
            write(36, 0, 1.f);
            for (unsigned reg : {21u, 35u}) {
                write(reg, 1, -.5f);
                write(reg, 3, bias * (242.f / 360));
            }
        }
    }
    if (kept) {
        kept->regs[kPaScWindowScissorBr - kRegFirst] = 640u | 360u << 16;
        kept->regs[kPaClVportXScale + 2 - kRegFirst] = std::bit_cast<uint32_t>(-180.f);
        kept->regs[kPaClVportXScale + 3 - kRegFirst] = std::bit_cast<uint32_t>(180.f);
        kept->changed_regs[0] = kept->changed_regs[1] = ~0ull;
    }
    return true;
}

}  // namespace crackdown
