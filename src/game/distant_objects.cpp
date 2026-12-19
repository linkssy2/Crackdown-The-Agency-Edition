#include "../common/graphics_quality.h"
#include "distant_layout.h"

#include <atomic>
#include <cstring>
#include <limits>

using crackdown::ImageValue;

namespace {
bool FirstChange(std::atomic<unsigned>& reported, unsigned quality) {
    const unsigned bit = 1u << quality;
    return !(reported.load(std::memory_order_relaxed) & bit) &&
           !(reported.fetch_or(bit, std::memory_order_relaxed) & bit);
}

bool ObjectLayoutMatches() {
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x823B6340, 0x823F6C58, 0x80E10050},
        {0x823B6344, 0x823F6C5C, 0x80610058},
        {0x823B6354, 0x823F6C6C, 0x7D7CFA14},
        {0x823B64C8, 0x823F6DE0, 0x98FE0324},
        {0x823B64D0, 0x823F6DE8, 0x987E0325},
        {0x823B68EC, 0x823F7204, 0x894A0332},
        {0x823B453C, 0x823F4D8C, 0x895F0322},
        {0x823B6668, 0x823F6F80, 0xECCC0032},
        {0x823B666C, 0x823F6F84, 0xED8B502A},
        {0x823B66F0, 0x823F7008, 0xFF066000},
        {0x823B66F8, 0x823F7010, 0xEC0C482A},
        {0x823B66FC, 0x823F7014, 0xFF060000},
        {0x827248CC, 0x827ADAF4, 0xD01F0024},
        {0x82724910, 0x827ADB38, 0xC03F0024},
        {0x8271EBE0, 0x827A7E28, 0x4BFFAA51},
        {0x82721B68, 0x827AAD90, 0xC02B0024},
        {0x82721EE8, 0x827AB110, 0xC02B0024},
        {0x82568B28, 0x825D3558, 0xC00BD5A0, 0xC00B7F18},
        {0x82568B30, 0x825D3560, 0xEC0D002A},
        {0x82568B64, 0x825D3594, 0xFF0D0000},
        {0x82568CF0, 0x825D3720, 0x1000B8C3},
        {0x82568CFC, 0x825D372C, 0x19380210},
        {0x82568D48, 0x825D3778, 0x11A96EC6},
        {0x82568DC4, 0x825D37F4, 0x481B5D4D, 0x481D4565},
        {0x8272489C, 0x827ADAC4, 0xC19F0098},
        {0x827248A0, 0x827ADAC8, 0xFF0D6000},
        {0x82568C2C, 0x825D365C, 0x3AEB3CC0, 0x3AEBAFB0},
        {0x82568C3C, 0x825D366C, 0x3BEBB750, 0x3BEB2F00},
        {0x82568D78, 0x825D37A8, 0x2B0B0000},
        {0x82568D84, 0x825D37B4, 0xD00A000C},
        {0x82568D9C, 0x825D37CC, 0x396B0004},
        {0x82568DA0, 0x825D37D0, 0x917F0000},
    });
    return verified;
}

} // namespace

void ScaleForestGroupRadius(PPCContext& ctx, uint8_t*) {
    const auto quality = crackdown::ViewDistanceLevel();
    if (quality && ctx.f[0] == 600.0 && ObjectLayoutMatches())
        ctx.f[0] = quality == 2 ? 1200.0 : 900.0;
}

void ScaleForestInstanceRadius(PPCContext& ctx, uint8_t*) {
    const auto quality = crackdown::ViewDistanceLevel();
    if (!quality || !ObjectLayoutMatches()) return;
    const PPCf32x4 radius = (PPCf32x4)ctx.v[9];
    if (radius[0] == 360000.f && radius[1] == 360000.f && radius[2] == 360000.f && radius[3] == 360000.f)
        ctx.v[9] = (PPCVec)(radius * (quality == 2 ? 4.f : 2.25f));
}

void CheckForestAdmission(PPCContext& ctx, uint8_t* base) {
    // The caller captures its radius before the loop. A live settings change
    // must not turn off bounds checks halfway through filling the list.
    if (!ctx.r[11] || !base || !ObjectLayoutMatches()) return;
    // The 1000-pointer native shortlist ends where the next static object begins.
    const uint32_t list = ImageValue(0x835AB750, 0x835D2F00), begin = list + 16, end = begin + 4 * 1000;
    if (uint32_t(ctx.r[31]) != list) return;
    const uint32_t next = ppc_ld32(base + list);
    if (next < begin || next > end || (next & 3)) {
        ctx.r[11] = 0;
        return;
    }
    const uint32_t stack = uint32_t(ctx.r[1]);
    if (!stack || (stack & 3) || stack > UINT32_MAX - 115 || !mem::IsCommitted(stack + 112)) {
        ctx.r[11] = 0;
        return;
    }
    const float squared = ppc_ldf32(base + stack + 112);
    if (next == end) {
        // Retain all original-radius trees in their native order ahead of extra distant admissions.
        if (squared < 360000.f) {
            for (uint32_t slot = end - 4; slot >= begin; slot -= 4) {
                const auto tree = ppc_ld32(base + slot);
                if (!tree || (tree & 3) || tree > UINT32_MAX - 15 || !mem::IsCommitted(tree + 12)) break;
                if (ppc_ldf32(base + tree + 12) < 360000.f) continue;
                std::memmove(base + slot, base + slot + 4, end - slot - 4);
                ppc_st32(base + list, end - 4);
                return; // The guest appends this tree into the freed slot.
            }
        }
        ctx.r[11] = 0;
        return;
    }
    static std::atomic<unsigned> reported{};
    const auto quality = crackdown::ViewDistanceLevel();
    if (!quality || (reported.load(std::memory_order_relaxed) & (1u << quality))) return;
    const float radius = quality == 2 ? 1200.f : 900.f;
    if (squared >= 360000.f && squared < radius * radius &&
        ppc_ldf32(base + ImageValue(0x830C3CC0, 0x830EAFB0)) == 360000.f && FirstChange(reported, quality))
        LOGR("Crackdown forest view distance level=%u admitted_distance_sq=%.9g native_radius=600 selected_radius=%.9g",
             unsigned(quality), double(squared), double(radius));
}

void ScaleTreeFadeEnd(PPCContext& ctx, uint8_t*) {
    const auto quality = crackdown::ViewDistanceLevel();
    if (!quality || !ObjectLayoutMatches()) return;
    const float end = static_cast<float>(ctx.f[12]);
    const float scale = quality == 2 ? 2.f : 1.5f;
    if (end > 0.f && end <= std::numeric_limits<float>::max() / scale)
        ctx.f[12] = end * scale;
}

void ChooseDistantTreeLod(PPCContext& ctx, uint8_t* base) {
    const unsigned quality = crackdown::DistantTerrainLevel();
    const double native = ctx.f[1];
    if (!quality || !(native > 0.0 && native < 1.0) || !base || !ObjectLayoutMatches()) return;
    const auto tree = static_cast<uint32_t>(ctx.r[31]);
    if (!tree || (tree & 3) || tree > UINT32_MAX - 39 || !mem::IsCommitted(tree + 36)) return;
    const float lod = quality == 2 ? 1.0f : float(0.5 + 0.5 * native);
    // The draw list compares the returned value and component geometry rereads the same cached float.
    ppc_stf32(base + tree + 36, lod);
    ctx.f[1] = lod;
    static std::atomic<unsigned> reported{};
    if (lod != native && FirstChange(reported, quality))
        LOGR("Crackdown tree LOD level=%u native=%.9g selected=%.9g", quality, native, double(lod));
}

namespace {
void Promote(uint64_t& selected, unsigned resident, unsigned quality) {
    const auto native = static_cast<uint32_t>(selected);
    if (native == 0 || native > 3) return; // -1 is one endpoint of a normal fade to invisibility.
    for (unsigned step = 0; step < native; ++step) {
        const unsigned tier = quality == 2 ? step : native - 1 - step;
        if (resident & (1u << tier)) {
            selected = tier;
            return;
        }
    }
}
}

void ChooseDistantObjectLod(PPCContext& ctx, uint8_t* base) {
    const unsigned quality = crackdown::DistantTerrainLevel();
    if (!quality || !ObjectLayoutMatches() || !base) return;
    const auto slot = static_cast<uint32_t>(ctx.r[30]);
    if (!slot || slot > UINT32_MAX - 802 || !mem::IsCommitted(slot + 802)) return;
    const uint8_t mask = base[slot + 802]; // Active slot + 802, also used by the native draw's resident-mesh test.
    const auto old_first = ctx.r[7], old_second = ctx.r[3];
    Promote(ctx.r[7], mask, quality);
    Promote(ctx.r[3], mask, quality);
    static std::atomic<unsigned> reported{};
    if ((ctx.r[7] != old_first || ctx.r[3] != old_second) && FirstChange(reported, quality))
        LOGR("Crackdown object LOD level=%u native=%d,%d selected=%d,%d resident_mask=0x%02X",
             quality, int32_t(old_first), int32_t(old_second), int32_t(ctx.r[7]), int32_t(ctx.r[3]), unsigned(mask & 15));
}

void ScaleDistantObjectView(PPCContext& ctx, uint8_t*) {
    const unsigned quality = crackdown::ViewDistanceLevel();
    if (!quality || !ObjectLayoutMatches()) return;
    const float distance = static_cast<float>(ctx.f[12]);
    const float scale = quality == 2 ? 2.0f : 1.5f;
    if (distance > 0.0f && distance <= std::numeric_limits<float>::max() / scale) {
        ctx.f[12] = distance * scale;
        // The terminal blend towards an invisible mesh is entered only for
        // f6 > f12. At Max keep a resident mesh through this last transition.
        // Preserve the authored tier transitions, zero sentinel, resource
        // checks and explicit visibility decisions later in the native path.
        if (quality == 2 && ctx.f[6] > ctx.f[12] && ctx.f[6] <= std::numeric_limits<float>::max())
            ctx.f[12] = ctx.f[6];
        static std::atomic<unsigned> reported{};
        if (ctx.f[12] != distance && FirstChange(reported, quality))
            LOGR("Crackdown object view distance level=%u native=%.9g selected=%.9g", quality, double(distance), ctx.f[12]);
    }
}
