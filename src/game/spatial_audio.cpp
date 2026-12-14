#include "cpu/ppc_context.h"
#include "core/log.h"

#include <array>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <cstring>

// Only verified normalized 3D-audio dots before native acos 8225F910.
// Host estimate/refinement rounding can put a finite cosine just outside its
// mathematical domain. Keep nonfinite values and their payloads for diagnosis.
namespace {
void ClampDot(PPCContext& ctx, uint32_t site) {
    std::array<uint32_t, 4> lanes;
    std::memcpy(lanes.data(), &ctx.v[1], sizeof(lanes));
    const auto original = lanes;
    for (auto& bits : lanes) {
        const uint32_t magnitude = bits & 0x7FFFFFFFu;
        if (magnitude > 0x3F800000u && magnitude < 0x7F800000u)
            bits = (bits & 0x80000000u) | 0x3F800000u;
    }
    std::memcpy(&ctx.v[1], lanes.data(), sizeof(lanes));
    if (lanes == original) return;
    static const bool trace = [] {
        const char* value = std::getenv("XEX_AUDIO_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    static std::atomic<unsigned> count{0};
    if (trace && count.load(std::memory_order_relaxed) < 16 &&
        count.fetch_add(1, std::memory_order_relaxed) < 16) {
        // Host lane order, matching the PPCContext vector representation.
        LOGR("audio-spatial-dot at=%08X lanes=%08X,%08X,%08X,%08X -> %08X,%08X,%08X,%08X values=%.9g,%.9g,%.9g,%.9g -> %.9g,%.9g,%.9g,%.9g",
             site, original[0], original[1], original[2], original[3], lanes[0], lanes[1], lanes[2], lanes[3],
             std::bit_cast<float>(original[0]), std::bit_cast<float>(original[1]),
             std::bit_cast<float>(original[2]), std::bit_cast<float>(original[3]),
             std::bit_cast<float>(lanes[0]), std::bit_cast<float>(lanes[1]),
             std::bit_cast<float>(lanes[2]), std::bit_cast<float>(lanes[3]));
    }
}
}  // namespace

void ClampSpatialAudioDot(PPCContext& ctx, uint8_t*) { ClampDot(ctx, 0x82252BCC); }

// These four corner azimuths form a reflector's angular interval. A NaN here
// poisons its center/width and every sound reflected from that surface.
void ClampReflectorCorner0(PPCContext& ctx, uint8_t*) { ClampDot(ctx, 0x82253B50); }
void ClampReflectorCorner1(PPCContext& ctx, uint8_t*) { ClampDot(ctx, 0x82253C4C); }
void ClampReflectorCorner2(PPCContext& ctx, uint8_t*) { ClampDot(ctx, 0x82253D48); }
void ClampReflectorCorner3(PPCContext& ctx, uint8_t*) { ClampDot(ctx, 0x82253E44); }
