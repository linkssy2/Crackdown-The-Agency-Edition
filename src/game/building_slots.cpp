#include "../common/graphics_quality.h"
#include "building_slots.h"
#include "distant_layout.h"
#include "cpu/dispatch.h"

#include <cstring>

using crackdown::ImageValue;

namespace {
constexpr uint32_t kNative = 18, kBytes = 3493890;
constexpr uint32_t kBudget = 4624, kTableBytes = 8 * crackdown::kMaxDetailedBuildingSlots;
constexpr uint32_t kPage = mem::kPage, kMiB = 1024 * 1024;
// 82603C14..3C3C initializes the resident cursor. Its inline array ends at +4624.
static_assert(kNative <= crackdown::kMaxDetailedBuildingSlots &&
              crackdown::kMaxDetailedBuildingSlots <= (kBudget - 2624) / 4);

bool BuildingLayoutMatches() {
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x8253A834, 0x825A44C4, 0x57031838},
        {0x8253A858, 0x825A44F4, 0x4BE46DF9, 0x4BE1BECD},
        {0x8253A89C, 0x825A4538, 0x917D0000},
        {0x8253A914, 0x825A45B0, 0x4BE4653D, 0x4BE1BE11},
        {0x8253A924, 0x825A45C0, 0x7C6BF92E},
        {0x8253A934, 0x825A45D0, 0x934B0004},
        {0x8253A93C, 0x825A45D8, 0x931D0004},
        {0x8253B9AC, 0x825A566C, 0x909F0004},
        {0x8253B9B0, 0x825A5670, 0x4BFFEE59, 0x4BFFEE29},
        {0x82324ECC, 0x823590E0, 0x81630004},
        {0x82324ED0, 0x823590E4, 0x917E1210},
        {0x8253A540, 0x825A41D0, 0x4BE46681, 0x4BE1BF59},
        {0x82380E50, 0x823C03C0, 0x7D8802A6},
        {0x82380ED4, 0x823C0448, 0x386B0018, 0x386B0010},
        {0x82604578, 0x82676778, 0x7C701B78},
        {0x8260457C, 0x8267677C, 0x55CB063E},
        {0x82604D64, 0x82676F64, 0x80F01210},
        {0x82604FBC, 0x826771BC, 0x81701210},
        {0x8260503C, 0x8267723C, 0x81701210},
        {0x82624E50, 0x826971E8, 0x914B1210},
        {0x82624EC8, 0x82697260, 0x914B1210},
        {0x82625B00, 0x82697CE0, 0x91491210},
        {0x8253A844, 0x825A44D4, 0x3D60820C, 0x3D60820D},
        {0x8253A84C, 0x825A44DC, 0x3B2B68A8, 0x3B2BE2F0},
        {0x8253A850, 0x825A44EC, 0x38800039, 0x38A00039},
        {0x8253A854, 0x825A44F0, 0x7F25CB78, 0x38800000},
        {0x8253A8F8, 0x825A4594, 0x392001A4},
        {0x8253A90C, 0x825A45A8, 0x7F85E378},
        {0x8253A910, 0x825A45AC, 0x7F64DB78},
        {0x82324EB4, 0x823590C8, 0x388BB3F0, 0x388B3CC0},
        {0x82324EBC, 0x823590D0, 0x83CB4498, 0x83CBB990},
        {0x823809B0, 0x823BFF04, 0x396BFFE8, 0x396BFFF0},
        {0x82603C14, 0x82675E14, 0x397F0A30},
        {0x82603C3C, 0x82675E3C, 0x914B0000},
        {0x820DB3F0, 0x820E3CC0, 0x00520065},
        {0x820C68A8, 0x820CE2F0, 0x7A3A5C72},
    });
    return verified;
}

bool Backed(uint32_t address, uint32_t bytes) {
    if (address < 0x10000 || (address & 3) || address > UINT32_MAX - bytes) return false;
    for (uint64_t p = address & ~(kPage - 1); p < address + bytes; p += kPage)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

bool DetailPool(const uint8_t* base, uint32_t pool) {
    // Match the complete UTF-16 name used at 82324EB4, including its terminator.
    constexpr uint32_t bytes = sizeof(u"Ren_LOD1_cStaticEnvironment");
    return base && BuildingLayoutMatches() && Backed(pool, 12 + bytes) &&
           kernel::R32(pool + 8) == kBytes &&
           !std::memcmp(base + pool + 12, base + ImageValue(0x820DB3F0, 0x820E3CC0), bytes);
}

// These hooks run on the title's stream initializer and static-environment
// update. The guest owns both the table and every entry through normal unload.
struct DetailSlots {
    uint32_t pool{}, table{}, manager{}, allocated{}, applied{}, profile{};
    uint32_t samples{}, peakPages{}, mostResident{};
};
DetailSlots slots;

bool ValidBacking(uint32_t address) {
    // The aligned payload starts one page beyond the physical allocation.
    // Failure returns 0x18 on disc and zero on TU6 (16-byte header).
    return mem::InPhysical(address) && !(address & (kPage - 1)) && Backed(address, kBytes) &&
           mem::AllocationSize(address - kPage) >= kPage + kBytes;
}

uint32_t AllocateSlot(PPCContext& ctx, uint8_t* base) {
    // TU6 has a different entry point. Calling the disc-only body by
    // symbol on the update would reach the missing-function trap.
    auto* allocate = dispatch::Find(ImageValue(0x82380E50, 0x823C03C0));
    if (!allocate) return 0;
    // A failed 827424B8 can set the current guest thread's last error via
    // 82745FF8. Optional capacity must not change the caller's error state.
    const auto pcr = uint32_t(ctx.r[13]);
    const auto thread = Backed(pcr, 340) && !kernel::R32(pcr + 336) ? kernel::R32(pcr + 256) : 0;
    const auto error = Backed(thread, 356) ? thread + 352 : 0;
    const auto saved = error ? kernel::R32(error) : 0;
    // Both the debug marker and allocator class match the title's own call.
    PPCContext call = ctx;
    call.r[1] -= 96;
    ppc_st32(base + uint32_t(call.r[1]), uint32_t(ctx.r[1]));
    call.r[3] = kBytes;
    call.r[4] = kPage;
    call.r[5] = 21;
    call.r[6] = call.r[7] = 0;
    call.r[8] = ImageValue(0x820C68A8, 0x820CE2F0);
    call.r[9] = 420;
    call.lr = ImageValue(0x8253A918, 0x825A45B4);
    allocate(call, base);
    if (error && kernel::R32(error) != saved) ppc_st32(base + error, saved);
    return uint32_t(call.r[3]);
}
}

void ReserveBuildingTable(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[29]);
    if (pool == slots.pool) slots = {};
    // TU6 uses the aligned allocator for the table too. The verified
    // instructions at 825A44EC/F0 set class 57 in r5 and alignment 0 in r4.
    if (ctx.r[3] != 8 * kNative || ctx.r[4] != ImageValue(57, 0) || ctx.r[24] != kNative ||
        !DetailPool(base, pool) || kernel::R32(pool) || kernel::R32(pool + 4) != kNative) return;
    slots = {pool};
    ctx.r[3] = kTableBytes;
}

void ConfirmBuildingTable(PPCContext& ctx, uint8_t* base) {
    if (!slots.pool || slots.pool != uint32_t(ctx.r[29]) || ctx.r[24] != kNative ||
        ctx.r[27] != kPage || ctx.r[28] != 21 || !DetailPool(base, slots.pool)) return;
    const auto table = kernel::R32(slots.pool);
    if (!Backed(table, kTableBytes)) return;
    for (uint32_t i = 0; i < kNative; ++i) {
        if (!ValidBacking(kernel::R32(table + 8 * i)) || kernel::R32(table + 8 * i + 4) != UINT32_MAX) {
            LOGR("Crackdown building table validation failed at slot=%u, retaining native count", i);
            return;
        }
    }
    slots.table = table;
    slots.allocated = slots.profile = kNative;
}

void KeepBuildingTableSize(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[31]);
    if (!slots.table || slots.pool != pool || !DetailPool(base, pool) || kernel::R32(pool) != slots.table ||
        kernel::R32(pool + 4) != slots.allocated) return;
    // 8253A824 skips allocation on re-entry. Keep all backing pointers
    // discoverable by the native release loop even under a smaller profile.
    slots.profile = ctx.r[4] < kNative ? uint32_t(ctx.r[4]) : kNative;
    ctx.r[4] = slots.allocated;
}

void ExpandBuildingTable(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[3]), manager = uint32_t(ctx.r[30]);
    if (!slots.table || slots.pool != pool || !DetailPool(base, pool) || kernel::R32(pool) != slots.table ||
        ctx.r[11] != slots.allocated || kernel::R32(pool + 4) != slots.allocated ||
        !Backed(manager, kBudget + 4) || manager != kernel::R32(ImageValue(0x82DE4498, 0x82E7B990))) return;
    const auto stack = uint32_t(ctx.r[1]);
    if (!slots.manager && !(stack & 15) && stack >= mem::kStackBase + 0x4000 &&
        stack <= mem::kStackEnd && Backed(stack - 0x4000, 0x4000)) {
        const auto initial = mem::Query().physical_used;
        // Establish all backing pointers before streaming starts. Live LOD
        // changes adjust only the admission limit, never table ownership.
        while (slots.allocated < crackdown::kMaxDetailedBuildingSlots) {
            // Leave 96 MiB for gameplay after the next slot, including
            // allocator alignment, rounding and the reserved low pages.
            const auto used = mem::Query().physical_used;
            if (used > (mem::kPhysicalSize - 100 * kMiB) / kPage) break;
            const uint32_t address = AllocateSlot(ctx, base);
            if (!ValidBacking(address)) break;
            const uint32_t entry = slots.table + 8 * slots.allocated;
            ppc_st32(base + entry, address);
            ppc_st32(base + entry + 4, UINT32_MAX);
            ++slots.allocated;
        }
        ppc_st32(base + pool + 4, slots.allocated);
        slots.peakPages = mem::Query().physical_used;
        LOGR("Crackdown building slots=%u pool=%08X table=%08X physical KiB=%u->%u",
             slots.allocated, pool, slots.table, initial * 4, slots.peakPages * 4);
    }
    slots.manager = manager;
    slots.applied = 0;
    ctx.r[11] = slots.profile;
}

void SelectBuildingBudget(PPCContext& ctx, uint8_t* base) {
    const auto manager = uint32_t(ctx.r[16]);
    if (!base || !slots.manager || slots.manager != manager || kernel::R32(ImageValue(0x82DE4498, 0x82E7B990)) != manager ||
        !Backed(slots.pool, 8) || kernel::R32(slots.pool) != slots.table ||
        kernel::R32(slots.pool + 4) != slots.allocated) return;
    const auto available = kernel::R32(manager + kBudget);
    const uint32_t extra = slots.profile == kNative && crackdown::DistantLodLevel() == 2
                               ? slots.allocated - kNative : 0;
    if (extra != slots.applied) {
        // 82624E50 reserves up to three slots. Keep its current deduction.
        if (available < slots.applied || available - slots.applied > kNative) return;
        const uint32_t selected = available - slots.applied + extra;
        ppc_st32(base + manager + kBudget, selected);
        slots.applied = extra;
        LOGR("Crackdown building admission=%u extra=%u", selected, extra);
    }
    if (slots.samples++ % 64) return;
    const uint32_t resident = (kernel::R32(manager + 2608) - (manager + 2624)) / 4;
    const uint32_t used = mem::Query().physical_used;
    if (used > slots.peakPages || (resident > slots.mostResident && resident <= slots.allocated)) {
        if (used > slots.peakPages) slots.peakPages = used;
        if (resident > slots.mostResident && resident <= slots.allocated) slots.mostResident = resident;
        LOGR("Crackdown building sample slots=%u admission=%u peak resident=%u peak physical KiB=%u",
             slots.allocated, kernel::R32(manager + kBudget), slots.mostResident, slots.peakPages * 4);
    }
}
