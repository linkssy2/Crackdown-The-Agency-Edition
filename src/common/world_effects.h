#pragma once

#include "gpu/shader_object.h"
#include "world_coordinates.h"
#include <cmath>

namespace crackdown {

// Paired effects are validated on both tiles. Only the upper draw and its fetches
// can be used for the whole view, as the lower depth fetch starts at row 480.
inline bool WorldEffect(const gpu::State& s, uint8_t* owned_constants, uint32_t scratch, uint32_t depth, int tile) {
    if (tile < -1 || tile > 1 || (tile == 1 && owned_constants)) return false;
    if (!s.ps) return tile == -1;
    const auto& ps = s.ps->info;
    const auto* bytes = owned_constants ? owned_constants : s.consts;
    auto shaders = [&](uint64_t vs, size_t v, uint64_t pixel, size_t p) {
        return s.vs && s.vs->hash == vs && s.vs->code.size() == v && s.ps->hash == pixel && s.ps->code.size() == p;
    };
    auto word = [](const uint8_t* data) {
        uint32_t v;
        std::memcpy(&v, data, sizeof(v));
        return __builtin_bswap32(v);
    };
    auto texture = [&](unsigned slot, uint32_t base, unsigned fmt, unsigned height) {
        if (!s.fetch || !base || slot >= ps.textures.size() || ps.textures[slot].dimension != 1 ||
            ps.textures[slot].fetch >= 32) return false;
        const auto* f = s.fetch + 24 * ps.textures[slot].fetch;
        return (word(f + 4) & 0xfffff03fu) == (base | fmt) &&
               word(f + 8) == (1279u | (height - 1) << 13) && (word(f + 20) & 0x600u) == 0x200u;
    };
    auto put = [&](unsigned offset, float f) {
        if (!owned_constants) return;
        const auto v = __builtin_bswap32(std::bit_cast<uint32_t>(f));
        std::memcpy(owned_constants + offset, &v, sizeof(v));
    };
    if (shaders(0x04e8e7971adbd641ull, 192, 0x21d800c611849b17ull, 105) ||
        shaders(0x88f72ce8fb4b836eull, 180, 0x19c24e5e0668c15full, 105) ||
        shaders(0xf628e5dd991c9d7dull, 117, 0x19c24e5e0668c15full, 105)) {
        // Both disc and DLC decals sample the normal texture at (depthUV.y - c8.w) * c8.z.
        if (tile < 0 || !bytes || !(s.vs->info.constants[0] & (1ull << 4)) ||
            !texture(0, depth, 23, 720) || !texture(1, scratch, 6, 484)) return false;
        const auto* c = bytes + 8 * 16;
        if (!(std::abs(std::bit_cast<float>(word(c + 8)) - 720.f / 484) < .00001f) ||
            !(std::abs(std::bit_cast<float>(word(c + 12)) - (tile ? 480.f / 720 : 0.f)) < .000001f)) return false;
        put(8 * 16 + 8, 1.f);
        put(8 * 16 + 12, 0.f);
        return true;
    }
    if (shaders(0x26a2bd12f2ad2bedull, 309, 0x3a6f4d1948a9f6ddull, 84)) {
        // The particle shader shares one VPOS Y multiplier between depth and normal reads.
        if (tile < 0 || !bytes || s.link.vpos_reg < 0 || !(ps.constants[1] >> 63) ||
            !texture(0, depth + (tile ? 1280u * 480 * 4 : 0), 23, 484) || !texture(1, scratch, 6, 484))
            return false;
        constexpr unsigned offset = (256 + 255) * 16;
        const auto* c = bytes + offset;
        if (word(c) != 0x3a99999au || word(c + 4) != std::bit_cast<uint32_t>(1.f / 1280) ||
            word(c + 8) != std::bit_cast<uint32_t>(1.f / 484) || word(c + 12)) return false;
        put(offset + 8, 1.f / 720);
        return true;
    }
    if (shaders(0x17e071c6d246312bull, 279, 0xafc9c644b05fabcfull, 54)) {
        // Both predicates use identical c21/c35 rows and full depth. Match the normal UV to depth.
        constexpr uint64_t rows = (1ull << (21 / 2)) | (1ull << (35 / 2));
        if (!bytes || (s.vs->info.constants[0] & rows) != rows ||
            !texture(0, depth, 23, 720) || !texture(2, scratch, 6, 484) ||
            word(bytes + 21 * 16 + 4) != std::bit_cast<uint32_t>(-.5f) ||
            word(bytes + 35 * 16 + 4) != std::bit_cast<uint32_t>(-.75f)) return false;
        if (owned_constants) std::memcpy(owned_constants + 35 * 16, bytes + 21 * 16, 16);
        return true;
    }
    return tile == -1 && WorldCoordinates(s, ps, owned_constants, scratch);
}

}  // namespace crackdown
