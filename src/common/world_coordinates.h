#pragma once

#include "gpu/state.h"
#include <bit>

namespace crackdown {

// The material shaders normalize VPOS against the 484-row shadow scratch map.
// A null output preflights the guest bank. Only the owned draw copy can change.
inline bool WorldCoordinates(const gpu::State& s, const gpu::ShaderInfo& ps, uint8_t* kept_consts,
                             uint32_t scratch_base) {
    if (ps.textures.empty()) return true;
    if (!scratch_base || !s.fetch) return false;
    auto read = [](const uint8_t* p) {
        uint32_t word;
        std::memcpy(&word, p, sizeof(word));
        return __builtin_bswap32(word);
    };
    for (const auto& texture : ps.textures) {
        if (texture.fetch >= 32) return false;
        const auto* fetch = s.fetch + 24 * texture.fetch;
        // 2D RGBA8, 1280x484. This address also holds a different post-process texture.
        if ((read(fetch + 4) & 0xfffff000u) != scratch_base) continue;
        if (texture.dimension != 1 || (read(fetch + 4) & 0x3fu) != 6u ||
            read(fetch + 8) != (1279u | 483u << 13) || (read(fetch + 20) & 0x600u) != 0x200u ||
            s.link.vpos_reg < 0 || !(ps.constants[1] >> 62)) return false;
        const uint8_t* bytes = kept_consts ? kept_consts : s.consts;
        if (!bytes) return false;
        auto patch = [&](unsigned offset, float y) {
            if (kept_consts) {
                const auto value = __builtin_bswap32(std::bit_cast<uint32_t>(y));
                std::memcpy(kept_consts + offset, &value, sizeof(value));
            }
            return true;
        };
        for (unsigned reg = 252; reg < 256; ++reg) {
            if (!(ps.constants[1] & (1ull << (reg / 2 - 64)))) continue;
            const unsigned offset = (256 + reg) * 16;
            const auto* c = bytes + offset;
            for (unsigned pair : {0u, 8u})
                if (read(c + pair) == std::bit_cast<uint32_t>(1.f / 484) &&
                    read(c + pair + 4) == std::bit_cast<uint32_t>(1.f / 1280))
                    return patch(offset + pair, 1.f / 720);
            // vfx_shaders.spk uses biased XY reciprocals in c255 instead of YX.
            if (reg == 255 && read(c) == 0x3a4d0000u && read(c + 4) == 0x3b0744e6u &&
                read(c + 8) == 0x3f800000u && read(c + 12) == 0x3f000000u)
                return patch(offset + 4, std::bit_cast<float>(0x3b0744e6u) * (484.f / 720));
        }
        return false;
    }
    return true;
}

}  // namespace crackdown
