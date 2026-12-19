#include "../common/graphics_quality.h"
#include "building_slots.h"
#include "distant_layout.h"
#include "core/diag.h"

#include <algorithm>
#include <cmath>
#include <iterator>

using crackdown::ImageValue;

namespace {
bool SkylineLayoutMatches() {
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x82605AF4, 0x82677CF4, 0x7CDA3378},
        {0x82605B4C, 0x82677D4C, 0x816B3F3C, 0x816BB3DC},
        {0x82605B5C, 0x82677D5C, 0x393E0900},
        {0x82605B90, 0x82677D90, 0x81090000},
        {0x82605BB0, 0x82677DB0, 0x816B0320},
        {0x82605BB8, 0x82677DB8, 0xD0010060},
        {0x82605BD0, 0x82677DD0, 0xD0010070},
        {0x82605BE8, 0x82677DE8, 0xD0010078},
        {0x82605BF0, 0x82677DF0, 0x4BFFFD29},
        {0x82605BF4, 0x82677DF4, 0xD02800E4},
        {0x820716F0, 0x820718E8, 0x461C4000},
        {0x820DBAAC, 0x820E437C, 0x8213AD28, 0x8214B500},
        {0x8213AD28, 0x8214B500, 0xC02300E4},
        {0x826052B0, 0x826774B0, 0x48003F61, 0x480045D9},
        {0x826052FC, 0x826774FC, 0x81561214},
        {0x82605758, 0x82677958, 0x808B163C, 0x808B1E80},
        {0x822966B4, 0x822BEDEC, 0x396B01B0},
        {0x822966BC, 0x822BEDF4, 0x39400006},
        {0x822966F8, 0x822BEE30, 0xC00B0010},
        {0x82296714, 0x822BEE4C, 0xEC0C0028},
        {0x82296730, 0x822BEE68, 0x396B0030},
        {0x82605A18, 0x82677C18, 0x80680320, 0x80680350},
        {0x82605A20, 0x82677C20, 0xEC2D0032},
        {0x82605A3C, 0x82677C3C, 0xD00800E4},
        {0x82605A68, 0x82677C68, 0xD00802E4},
        {0x82605A78, 0x82677C78, 0x80860014},
        {0x82605AB4, 0x82677CB4, 0xC00802E8},
        {0x82605AC4, 0x82677CC4, 0xD00802E8},
        {0x826050C0, 0x826772C0, 0xC01F02E8},
        {0x826050C4, 0x826772C4, 0xC1BC02E8},
        {0x820DB6F4, 0x820E3FC4, 0x8213AD28, 0x8214B500},
        {0x826041BC, 0x826763BC, 0x480003A5},
        {0x82604CC4, 0x82676EC4, 0x81700110},
        {0x82604D64, 0x82676F64, 0x80F01210},
        {0x82604D7C, 0x82676F7C, 0x7F28CB78},
        {0x82604DA0, 0x82676FA0, 0x894A0332},
        {0x82604FBC, 0x826771BC, 0x81701210},
        {0x82604FC0, 0x826771C0, 0x3B7B0001},
        {0x82604FC4, 0x826771C4, 0x7F1B5840},
        {0x82604FC8, 0x826771C8, 0x41990258},
        {0x82605220, 0x82677420, 0x81700110},
        {0x82605224, 0x82677424, 0x3AF70004},
        {0x82605228, 0x82677428, 0x7F175840},
        {0x8260522C, 0x8267742C, 0x409AFAC8},
        {0x826050CC, 0x826772CC, 0x41990110},
        {0x826051DC, 0x826773DC, 0x387A0004},
        {0x82C3E590, 0x82CCEF98, 0xFF7FFFFF},
        {0x82604D8C, 0x82676F8C, 0x81522708, 0x81529B64},
        {0x82604D94, 0x82676F94, 0x813C0170},
        {0x82604D98, 0x82676F98, 0x1D4A0340},
        {0x82605070, 0x82677270, 0x817F02F0},
        {0x826050AC, 0x826772AC, 0x817F02FC},
        {0x826059E0, 0x82677BE0, 0x816B3EA8, 0x816BB344},
        {0x820DB620, 0x820E3EF0, 0x82606798, 0x82678C28},
        {0x820DB9D8, 0x820E42A8, 0x82607928, 0x8267A128},
    });
    return verified;
}

bool ReadableRange(uint32_t addr, uint32_t size) {
    if (!addr || (addr & 3) || addr > UINT32_MAX - size) return false;
    for (uint64_t p = addr; p < uint64_t(addr) + size; p = (p & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

// The local gameplay camera and character must still identify each other.
// Skip non-interactive camera transitions and replay views.
uint32_t SkylineCamera(const uint8_t* base) {
    const auto scripted = ImageValue(0x82DE3EA8, 0x82E7B344), modeAddress = ImageValue(0x82DE3F90, 0x82E7B43C);
    if (!ReadableRange(scripted, modeAddress + 4 - scripted) || kernel::R32(scripted)) return 0;
    const auto mode = kernel::R32(modeAddress), player = kernel::R32(ImageValue(0x82DE3F3C, 0x82E7B3DC));
    if (mode == 2 || mode == 4 || !ReadableRange(player, ImageValue(0x1640, 0x1E84))) return 0;
    const auto camera = kernel::R32(player + ImageValue(0x163C, 0x1E80)), component = kernel::R32(player + 0x124);
    if (!ReadableRange(camera, ImageValue(0x1648, 0x1658)) ||
        kernel::R32(camera + ImageValue(0x1640, 0x1650)) != player || component < 0x20)
        return 0;
    const uint32_t character = component - 0x20;
    if (!ReadableRange(character, ImageValue(0x18C9, 0x1100)) ||
        kernel::R32(camera + ImageValue(0x1644, 0x1654)) != character ||
        !(base[character + ImageValue(0x18C8, 0x10FF)] & 2) ||
        (base[character + ImageValue(0x18C0, 0x10F6)] & ImageValue(8, 4))) return 0;
    // The local driver keeps the same gameplay camera. Match the title's
    // driver bits and vehicle field used by UpdateGameplayInputContext.
    const auto seat = base[character + ImageValue(0x1551, 0xD91)];
    if ((seat & 0x10) && (!crackdown::NativeWorldStreaming() || !(seat & 8) ||
        !ReadableRange(kernel::R32(character + ImageValue(0x15CC, 0xE04)), 4))) return 0;
    return camera;
}

// Native 82296698 uses dot(normal, point) - plane.w > radius for exclusion.
// Use the nearest corner of the actual box. Ramp the preference over the
// first 64 units of intersection to avoid a hard switch on a camera pan.
float BoxCoverage(const uint8_t* base, uint32_t camera, uint32_t box) {
    float lo[3], hi[3];
    for (unsigned j = 0; j < 3; ++j) {
        lo[j] = ppc_ldf32(base + box + 4 * j);
        hi[j] = ppc_ldf32(base + box + 16 + 4 * j);
        if (!std::isfinite(lo[j]) || !std::isfinite(hi[j]) || lo[j] > hi[j]) return 0;
    }
    float margin = 64;
    for (unsigned i = 0; i < 6; ++i) {
        const auto* plane = base + camera + 432 + 48 * i;
        float overlap = ppc_ldf32(plane + 16), norm = 0;
        for (unsigned j = 0; j < 3; ++j) {
            const float n = ppc_ldf32(plane + 4 * j);
            norm += n * n;
            overlap -= n * (n < 0 ? hi[j] : lo[j]);
        }
        if (!(norm > .98f && norm < 1.02f && overlap > 0) || !std::isfinite(overlap)) return 0;
        margin = std::min(margin, overlap);
    }
    return margin / 64;
}

// Local to one invocation of 82604560. Never append a visual candidate to
// the shared streaming/physics list, even temporarily.
struct ExtraBuildings {
    struct Entry { float distance2; uint32_t block; } entries[crackdown::kWorldDetailedBuildingSlots]{};
    uint32_t manager{}, end{}, budget{}, count{}, next{}, current{};
};
thread_local ExtraBuildings extra;

// The static block box moved in TU6. The model's slot-local box stays at +800.
uint32_t BlockBoxOffset() { return ImageValue(800, 848); }

bool StaticBlock(uint32_t block) {
    return ReadableRange(block, BlockBoxOffset() + 4) && kernel::R32(block) == ImageValue(0x820DB620, 0x820E3EF0);
}

bool InactiveBlock(uint32_t block, uint32_t state) {
    return StaticBlock(block) &&
           kernel::R32(block + 744) == 0xFF7FFFFF && !kernel::R32(block + 752) &&
           !kernel::R32(block + 756) && !kernel::R32(block + 760) && kernel::R32(block + 764) == state;
}

bool IdleResident(uint32_t block) {
    if (!InactiveBlock(block, 3)) return false;
    for (uint32_t at = extra.manager + 288; at < extra.end; at += 4)
        if (kernel::R32(at) == block) return false;
    for (unsigned i = 0; i < extra.count; ++i)
        if (extra.entries[i].block == block) return false;
    return true;
}
} // namespace

void PrepareVisibleBuildingSlots(PPCContext& ctx, uint8_t* base) {
    extra.next = extra.count = extra.current = 0;
    if (ctx.r[14] || !base || crackdown::DistantTerrainLevel() != 2 || !SkylineLayoutMatches()) return;
    const auto manager = uint32_t(ctx.r[16]);
    if (!ReadableRange(manager, 4656) || manager != kernel::R32(ImageValue(0x82DE4498, 0x82E7B990)) ||
        base[manager + 4652] || base[manager + 4653] || base[manager + 4654]) return;
    const auto begin = manager + 288, end = kernel::R32(manager + 272), budget = kernel::R32(manager + 4624);
    if (!budget || budget > crackdown::DetailedBuildingSlotLimit() ||
        end <= begin || (end & 3) || end >= begin + 4 * budget) return;
    const auto directory = kernel::R32(manager + 2596), slot = kernel::R32(ImageValue(0x82DE2708, 0x82E79B64));
    constexpr unsigned blocks = 503;
    if (slot > 1 || !ReadableRange(directory, 4 * blocks) ||
        kernel::R32(manager + 2600) != directory + 4 * blocks) return;
    const auto camera = SkylineCamera(base);
    if (!camera) return;
    const bool city = crackdown::CityDetailExperiment();
    const auto limit = std::min(city ? uint32_t(std::size(extra.entries)) : 8u, budget - (end - begin) / 4);
    extra.manager = manager;
    extra.end = end;
    extra.budget = budget;
    float eye[3];
    for (unsigned j = 0; j < 3; ++j) {
        eye[j] = ppc_ldf32(base + camera + 320 + j * 4);
        if (!std::isfinite(eye[j])) return;
    }
    // The ordinary spatial query ends around 240 units. Consider only
    // visible blocks with a resident coarse mesh. Include already loaded
    // fine meshes in the ranking so the next frame keeps the same choices.
    for (unsigned i = 0; i < blocks; ++i) {
        const auto block = kernel::R32(directory + 4 * i);
        if (!StaticBlock(block)) continue;
        const auto box = kernel::R32(block + BlockBoxOffset());
        if (!ReadableRange(box, 28)) continue;
        float d2 = 0;
        for (unsigned j = 0; j < 3; ++j) {
            const float lo = ppc_ldf32(base + box + j * 4), hi = ppc_ldf32(base + box + 16 + j * 4);
            const float d = std::max(0.f, std::max(lo - eye[j], eye[j] - hi));
            d2 += d * d;
        }
        if (!(d2 > 0 && std::isfinite(d2)) || (!city && d2 > 360.f * 360.f) ||
            (extra.count == limit && d2 >= extra.entries[limit - 1].distance2)) continue;
        uint32_t at = begin;
        while (at != end && kernel::R32(at) != block) at += 4;
        if (at != end || BoxCoverage(base, camera, box) <= 0) continue;
        const auto model = kernel::R32(block + 368);
        if (!ReadableRange(model, slot * 832 + 819) ||
            !ReadableRange(kernel::R32(model + slot * 832 + 800), 28)) continue;
        const auto mask = base[model + slot * 832 + 818] & 15;
        if (mask != 4 && mask != 5) continue;
        unsigned pos = 0;
        while (pos < extra.count && extra.entries[pos].distance2 <= d2 && extra.entries[pos].block != block) ++pos;
        if (pos < extra.count && extra.entries[pos].block == block) continue;
        if (extra.count < limit) ++extra.count;
        for (unsigned j = extra.count - 1; j > pos; --j) extra.entries[j] = extra.entries[j - 1];
        extra.entries[pos] = {d2, block};
    }
    if (city && diag::Perf()) {
        static thread_local unsigned samples = 0;
        if (samples++ % 120 == 0) {
            const auto count = ImageValue(0x8310D940, 0x83134ED0);
            const auto lights = ReadableRange(count, 4) ? kernel::R32(count) : 0;
            float finest = 0;
            unsigned ready = 0;
            for (unsigned j = 0; j < extra.count; ++j) {
                const auto model = kernel::R32(extra.entries[j].block + 368);
                if (ReadableRange(model, slot * 832 + 819) && (base[model + slot * 832 + 818] & 1)) {
                    ++ready;
                    finest = std::sqrt(extra.entries[j].distance2);
                }
            }
            LOGR("Crackdown city test native=%u candidates=%u farthest=%.1f finest=%.1f budget=%u sphere_lights=%u "
                 "skyline=%u installed=%u fine_visible=%u eye=%.1f,%.1f,%.1f",
                 (end - begin) / 4, extra.count, extra.count ? std::sqrt(extra.entries[extra.count - 1].distance2) : 0.f,
                 finest, budget, lights, kernel::R32(manager + 4648), crackdown::InstalledSkylineGroups(base, manager),
                 ready, eye[0], eye[1], eye[2]);
        }
    }
}

bool NextVisibleBuilding(PPCContext& ctx, uint8_t* base) {
    extra.current = 0;
    if (extra.next >= extra.count || uint32_t(ctx.r[23]) != extra.end ||
        uint32_t(ctx.r[11]) != extra.end || uint32_t(ctx.r[16]) != extra.manager ||
        !base || crackdown::DistantTerrainLevel() != 2 || kernel::R32(extra.manager + 4624) != extra.budget)
        return false;
    // Old requests may occupy all slots even after leaving the camera.
    const auto residents = kernel::R32(extra.manager + 2608), start = extra.manager + 2624;
    if ((residents & 3) || residents < start || residents > start + 4 * extra.budget) return false;
    const bool full = residents == start + 4 * extra.budget;
    if (full) {
        bool idle = false;
        for (auto at = start; at < residents; at += 4)
            if (IdleResident(kernel::R32(at))) { idle = true; break; }
        if (!idle) return false;
    }
    while (extra.next < extra.count) {
        const auto candidate = extra.entries[extra.next].block;
        auto at = start;
        while (at < residents && kernel::R32(at) != candidate) at += 4;
        if (at == residents && (!full || InactiveBlock(candidate, 0))) break;
        ++extra.next;
    }
    if (extra.next == extra.count) return false;
    // Rejoin at the native resident mask check. The loop increments r23
    // before the end test. Keep the cursor at the end for these extra draws.
    ctx.r[23] -= 4;
    extra.current = extra.entries[extra.next++].block;
    ctx.r[28] = extra.current;
    ctx.r[7] = extra.budget;
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    if (!reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown building view additional=%u first_distance=%.2f budget=%u",
             extra.count, std::sqrt(extra.entries[0].distance2), extra.budget);
    return true;
}

bool ProtectVisibleBuilding(PPCContext& ctx, uint8_t* base) {
    if (!extra.current || uint32_t(ctx.r[28]) != extra.current || uint32_t(ctx.r[16]) != extra.manager)
        return false;
    // Called inside the title's lock. Revalidate the exact chosen victim,
    // including the case where native code advanced past the first slot.
    if (!base || kernel::R32(extra.manager + 272) != extra.end ||
        kernel::R32(extra.manager + 4624) != extra.budget || crackdown::DistantTerrainLevel() != 2) return true;
    if (IdleResident(uint32_t(ctx.r[31]))) return false;
    // Retry the same request after unlock. The native victim cursor advances
    // at 82604FC0 and stops at the slot budget, even on a protected tail.
    if (extra.next && extra.entries[extra.next - 1].block == extra.current) --extra.next;
    return true;
}

void PrioritizeDistantBuildings(PPCContext& ctx, uint8_t* base) {
    // 82605918 returns 10000 - distance outside a skyline box. Preserve the
    // first 300 units and the ordering of all near blocks. The native sort,
    // resource cache, eviction, cross-fades and collision lists remain intact.
    const float distance = 10000.f - static_cast<float>(ctx.f[1]);
    if (crackdown::ViewDistanceLevel() != 2 || uint32_t(ctx.r[26]) != 1 ||
        !(distance > 300 && distance < 10000) || !base || !SkylineLayoutMatches()) return;
    const auto group = uint32_t(ctx.r[8]), stack = uint32_t(ctx.r[1]);
    if (!ReadableRange(group, 232) || kernel::R32(group) != ImageValue(0x820DB9D8, 0x820E42A8) ||
        !ReadableRange(stack, 128)) return;
    const uint32_t camera = SkylineCamera(base);
    if (!camera) return;
    const float preference = crackdown::CityDetailExperiment() ? (distance - 300.f) * .9f
                                                              : std::min(200.f, (distance - 300.f) * .25f);
    const float gain = preference * BoxCoverage(base, camera, stack + 96);
    if (gain > 0) {
        const float native = static_cast<float>(ctx.f[1]);
        ctx.f[1] = native + gain;
        static std::atomic<bool> reported{};
        if (!reported.load(std::memory_order_relaxed) && !reported.exchange(true, std::memory_order_relaxed))
            LOGR("Crackdown skyline priority native=%.2f selected=%.2f distance=%.2f", native, ctx.f[1], distance);
    }
}

void PrioritizeDetailedBuildings(PPCContext& ctx, uint8_t* base) {
    // The static renderer always asks for the finest resident mesh. Its
    // high-detail block competes for a slot separately from the skyline.
    // +228 and +740 already have the native scores. Change only the visual
    // eviction comparison at +744, before the native visibility adjustment.
    if (crackdown::DistantTerrainLevel() != 2 || !base || !SkylineLayoutMatches()) return;
    const auto point = uint32_t(ctx.r[6]), block = uint32_t(ctx.r[8]);
    if (!ReadableRange(point, 25) || !base[point + 24] || !StaticBlock(block)) return;
    const float radius = ppc_ldf32(base + point + 16);
    const float native = float(ctx.f[1]);
    const float distance = radius * 2.f - native;
    if (!(radius > 0.f && distance > 150.f && native > 0.f && std::isfinite(distance))) return;
    const auto camera = kernel::R32(point + 20), box = kernel::R32(block + BlockBoxOffset());
    if (!camera || camera != SkylineCamera(base) || !ReadableRange(box, 28)) return;
    // Keep nearby buildings ahead of distant ones, even on a fast camera turn.
    const float gain = std::min(60.f, (distance - 150.f) * .4f) * BoxCoverage(base, camera, box);
    if (gain > 0.f) {
        ctx.f[1] = native + gain;
        static std::atomic_flag reported = ATOMIC_FLAG_INIT;
        if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
            LOGR("Crackdown detailed building priority native=%.2f selected=%.2f distance=%.2f", native, ctx.f[1], distance);
    }
}
