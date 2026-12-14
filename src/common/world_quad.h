#pragma once

#include "gpu/shader_object.h"
#include "gpu/state.h"
#include <bit>
#include <cstring>

namespace crackdown {

// Crackdown's BeginVertices strips at 825AAD08, 825A908C and 825A972C.
// Validate both tiles before replacing the upper draw's stream in separate storage.
inline bool WorldQuad(const gpu::State& s, const gpu::DrawArgs& a, unsigned role, unsigned tile,
                      uint8_t* output128) {
    struct Pair { uint64_t vs, ps; unsigned vs_words, ps_words; };
    static constexpr Pair pairs[] = {
        {0xBD165A5300475DB2ull, 0x4694F3091C2404B0ull, 36, 324}, // shadow
        {0xA42B9C6092F1F262ull, 0x9AAF310CEA2E40E0ull, 24, 21},  // half-resolution normal/depth
        {0x96DFCA1EDC5909E9ull, 0x8F60A4923D517B4Cull, 27, 120}, // outline
        {0x5D96EB78DB841D4Cull, 0x75713E31B95C7230ull, 24, 15},  // light composite
    };
    const bool half = role == 1;
    if (role >= 4 || tile >= 2 || !s.vs || !s.ps || s.tile_target == half ||
        s.Reg(gpu::kPaClVteCntl) != 0x400 || !a.snapshot || a.fenced || a.indices ||
        a.start || a.base_vertex || a.prim != gpu::kPrimTriangleStrip || a.count != 4 || !a.streams)
        return false;
    const auto& pair = pairs[role];
    if (s.vs->hash != pair.vs || s.ps->hash != pair.ps || s.vs->code.size() != pair.vs_words ||
        s.ps->code.size() != pair.ps_words || s.vs->info.fetches.size() != 2) return false;

    const unsigned stride = half ? 32 : 24;
    const uint8_t* data = a.streams[0].data;
    if (!data) return false;
    for (unsigned i = 0; i < 2; ++i) {
        const auto& f = a.streams[i];
        const bool uv2 = i && !half;
        if (f.data != data || f.first || f.size != 4 * stride || f.endian != 2 ||
            f.fetch.address != 16 * i || f.fetch.stride != stride ||
            f.fetch.format != (uv2 ? 0xE5u : 0xE6u) || f.fetch.swizzle != (uv2 ? 0xB08u : 0x688u))
            return false;
    }
    const float top = tile ? 480.f : 0.f, bottom = tile ? 720.f : 484.f;
    const float width = half ? 640.f : 1280.f;
    const float height = half ? 360.f : 720.f;
    // TL, TR, BL, BR. The lower tile uses only 240/484 of the scratch texture.
    // Half resolution carries an additional global depth UV. The composite uses all of its local texture.
    for (unsigned i = 0; i < 4; ++i) {
        const float u = float(i & 1), v = float(i >> 1);
        const float y = v ? bottom : top;
        const float local_v = role == 3 ? v : (y - top) / 484.f;
        const float expected[] = {u * width - .5f, (half ? (y - top) * .5f : y) - .5f,
                                  0, 1, u, local_v, u, y / 720.f};
        for (unsigned j = 0; j < stride / 4; ++j) {
            uint32_t word;
            std::memcpy(&word, data + i * stride + j * 4, 4);
            word = __builtin_bswap32(word);
            const uint32_t want = std::bit_cast<uint32_t>(expected[j]);
            // The title uses both reciprocal-multiply and direct division for UV endpoints.
            const unsigned tolerance = (j == 5 || j == 7) && want ? 1u : 0u;
            if (word < want - tolerance || word > want + tolerance) return false;
        }
    }
    if (!output128) return true;
    if (uintptr_t(output128) - uintptr_t(data) < 4 * stride ||
        uintptr_t(data) - uintptr_t(output128) < 4 * stride) return false;
    for (unsigned i = 0; i < 4; ++i) {
        const float u = float(i & 1), v = float(i >> 1);
        const float full[] = {u * width - .5f, v * height - .5f, 0, 1, u, v, u, v};
        for (unsigned j = 0; j < stride / 4; ++j) {
            const uint32_t word = __builtin_bswap32(std::bit_cast<uint32_t>(full[j]));
            std::memcpy(output128 + i * stride + j * 4, &word, 4);
        }
    }
    return true;
}

}  // namespace crackdown
