#include "../common/graphics_quality.h"
#include "building_slots.h"
#include "distant_layout.h"
#include "cpu/dispatch.h"

#include <atomic>
#include <cstring>

using crackdown::ImageValue;

namespace {
constexpr uint32_t kNative = 18, kBytes = 3493890;
constexpr uint32_t kSkyNative = 7, kSkyBytes = 5611520, kSkyLimit = 12, kWorldSkyLimit = 35;
// 8253A194 / 825A3E24 falls through to 22 for LOD3. LOD1 and LOD2 branch to 21.
constexpr uint32_t BuildingClass(uint32_t bytes) { return bytes == kSkyBytes ? 22 : 21; }
constexpr uint32_t kBudget = 4624, kSkyBudget = 4628;
constexpr uint32_t kPage = mem::kPage, kMiB = 1024 * 1024;
// 82603C14..3C3C initializes the resident cursor. Its inline array ends at +4624.
static_assert(kNative <= crackdown::kMaxDetailedBuildingSlots &&
              crackdown::kMaxDetailedBuildingSlots <= crackdown::kCityDetailedBuildingSlots &&
              crackdown::kCityDetailedBuildingSlots <= crackdown::kWorldDetailedBuildingSlots &&
              crackdown::kWorldDetailedBuildingSlots <= (kBudget - 2624) / 4);
static_assert(kSkyNative <= kSkyLimit && kSkyLimit <= kWorldSkyLimit);

uint32_t TableBytes(bool sky) {
    const auto limit = crackdown::NativeWorldStreaming() ? kWorldSkyLimit : kSkyLimit;
    return 8 * (sky ? limit : crackdown::DetailedBuildingSlotLimit());
}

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

bool SkylinePoolLayoutMatches() {
    // The second lookup stores the LOD3 pool count at +4628. The cLOD4
    // request loop checks that budget and increments the active count at +4648.
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x8253A188, 0x825A3E18, 0x388B689C, 0x388BE2E4},
        {0x8253A18C, 0x825A3E1C, 0x48582E2D, 0x485A276D},
        {0x8253A194, 0x825A3E24, 0x419A0014},
        {0x8253A198, 0x825A3E28, 0x38600016},
        {0x8253A1A0, 0x825A3E30, 0x38600015},
        {0x82324EDC, 0x823590F0, 0x388BB428, 0x388B3CF8},
        {0x82324EE0, 0x823590F4, 0x482162C1, 0x4824BD5D},
        {0x82324EEC, 0x82359100, 0x81630004},
        {0x82324EF0, 0x82359104, 0x917E1214},
        {0x826052B4, 0x826774B4, 0x817608F0},
        {0x826052FC, 0x826774FC, 0x81561214},
        {0x82605330, 0x82677530, 0x81761228},
        {0x8260534C, 0x8267754C, 0x91761228},
        {0x82605364, 0x82677564, 0x4BF358E5, 0x4BF2D395},
        {0x820DB434, 0x820E3D04, 0x00440033},
    });
    return verified;
}

bool WorldLayoutMatches() {
    // Class 57 uses the title's regular heap, including its own alignment
    // and release header. Verify the selector, allocation and both unloads.
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x823BD280, 0x823FE040, 0x7C751B78},
        {0x823BD294, 0x823FE054, 0x7FF52214},
        {0x823BD2A0, 0x823FE060, 0x815FFFF8},
        {0x823BD2A4, 0x823FE064, 0x7F0A5840},
        {0x823BD2A8, 0x823FE068, 0x409A02A0, 0x409A02AC},
        {0x823BD528, 0x823FE2F4, 0x93F5004C},
        {0x823BD55C, 0x823FE32C, 0x83A3004C},
        {0x823BD564, 0x823FE334, 0x419A0058},
        {0x8209EE5C, 0x820A4390, 0x823802D0, 0x823BF818},
        {0x823802D0, 0x823BF818, 0x81630010, 0x8163000C},
        {0x823803D8, 0x823BF920, 0x8238041C, 0x823BF964},
        {0x8238041C, 0x823BF964, 0x38600000},
        {0x82380EC0, 0x823C0430, 0x409A000C},
        {0x82380ECC, 0x823C043C, 0x4BFFFBAD, 0x4BFFFB95},
        {0x82380AC8, 0x823C0020, 0x4BFFE979, 0x4BFFEA39},
        {0x82380B4C, 0x823C00B0, 0x396BFFE8, 0x396BFFF0},
        {0x82380298, 0x823BF7E0, 0x917E0011, 0x997E000B},
        {0x82380BD8, 0x823C0140, 0x3964FFE8, 0x3964FFF0},
        {0x82380D88, 0x823C02F0, 0x4BFFE9B9, 0x4BFFEA69},
        {0x8253A3D8, 0x825A4068, 0x7D8802A6},
        {0x8253A548, 0x825A41D8, 0x4BE46731, 0x4BE1C009},
        {0x8253A5E8, 0x825A4278, 0x7D8802A6},
        {0x8253A738, 0x825A43C8, 0x4BE46489, 0x4BE1BD61},
        {0x8253A740, 0x825A43D0, 0x4BE46539, 0x4BE1BE11},
    });
    return verified;
}

// The large-page heap is shared with the title. Leave at least 192 MiB
// for unrelated allocations, allowing for rounding and alignment as well.
bool HeapHasSpace(uint32_t bytes) {
    uint32_t free = 0;
    for (uint32_t at = mem::kLargeBase; at < mem::kLargeEnd;) {
        mem::RegionInfo region{};
        if (!mem::QueryVirtual(at, region) || !region.size || region.size > mem::kLargeEnd - at) return false;
        if (region.state == 0x10000) free += region.size; // MEM_FREE
        if (free >= 192 * kMiB + bytes + 2 * mem::kLargePage) return true;
        at += region.size;
    }
    return false;
}

// Payloads start on page boundaries. Each page records its own slot's
// exclusive end, so even adjacent allocations cannot be read as one stream.
std::atomic<uint32_t> worldEnds[(mem::kLargeEnd - mem::kLargeBase) / kPage]{};

bool RegisterGeometry(uint32_t address, uint32_t bytes) {
    if (address < mem::kLargeBase + kPage || address > mem::kLargeEnd - bytes ||
        (address & (kPage - 1)) || !Backed(address - 24, bytes + 24)) return false;
    // Verify the same descriptor that the native free reconstructs. TU6
    // packs the marker, alignment and allocation class into a smaller header.
    const auto header = address - ImageValue(24, 16);
    if (crackdown::tu6) {
        if (kernel::R8(header + 6) != 83 || kernel::R32(header) != bytes ||
            kernel::R16(header + 8) != kPage || kernel::R8(header + 11) != 57) return false;
    } else {
        if (kernel::R32(header) != 83 || kernel::R32(header + 8) != bytes ||
            kernel::R32(header + 12) != kPage || kernel::R32(header + 17) != 57) return false;
    }
    const auto end = address + bytes;
    for (auto at = address; at < end; at += kPage)
        if (worldEnds[(at - mem::kLargeBase) / kPage].load(std::memory_order_relaxed)) return false;
    for (auto at = address; at < end; at += kPage)
        worldEnds[(at - mem::kLargeBase) / kPage].store(end, std::memory_order_release);
    mem::RegisterSnapshotRange(address, bytes);
    return true;
}

void ForgetGeometry() {
    if (!crackdown::NativeWorldStreaming()) return;
    for (auto& end : worldEnds) end.store(0, std::memory_order_release);
    mem::ClearSnapshotRanges();
}

bool BuildingPool(const uint8_t* base, uint32_t pool, bool sky) {
    // Match the complete UTF-16 name used by the lookup, including its terminator.
    constexpr uint32_t bytes = sizeof(u"Ren_LOD1_cStaticEnvironment");
    static_assert(bytes == sizeof(u"Ren_LOD3_cStaticEnvironment"));
    const auto name = sky ? ImageValue(0x820DB428, 0x820E3CF8) : ImageValue(0x820DB3F0, 0x820E3CC0);
    return base && BuildingLayoutMatches() && Backed(pool, 12 + bytes) &&
           (!sky || (crackdown::CityDetailExperiment() && SkylinePoolLayoutMatches())) &&
           kernel::R32(pool + 8) == (sky ? kSkyBytes : kBytes) &&
           !std::memcmp(base + pool + 12, base + name, bytes);
}

// These hooks run on the title's stream initializer and static-environment
// update. The guest owns both the table and every entry through normal unload.
struct BuildingSlots {
    uint32_t pool{}, table{}, manager{}, allocated{}, applied{}, profile{};
    uint32_t samples{}, peakPages{}, mostResident{};
};
BuildingSlots slots, skyline;

bool OwnsTable(const uint8_t* base, const BuildingSlots& state, bool sky) {
    return state.table && BuildingPool(base, state.pool, sky) &&
           kernel::R32(state.pool) == state.table && kernel::R32(state.pool + 4) == state.allocated;
}

bool ValidBacking(uint32_t address, uint32_t bytes) {
    // The aligned payload starts one page beyond the physical allocation.
    // Failure returns 0x18 on disc and zero on TU6 (16-byte header).
    return mem::InPhysical(address) && !(address & (kPage - 1)) && Backed(address, bytes) &&
           mem::AllocationSize(address - kPage) >= kPage + bytes;
}

uint32_t AllocateSlot(PPCContext& ctx, uint8_t* base, uint32_t bytes, bool useHeap) {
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
    // Keep the guest allocator in charge of both physical and heap slots.
    PPCContext call = ctx;
    call.r[1] -= 96;
    ppc_st32(base + uint32_t(call.r[1]), uint32_t(ctx.r[1]));
    call.r[3] = bytes;
    call.r[4] = kPage;
    call.r[5] = useHeap ? 57 : BuildingClass(bytes);
    call.r[6] = call.r[7] = 0;
    call.r[8] = ImageValue(0x820C68A8, 0x820CE2F0);
    call.r[9] = 420;
    call.lr = ImageValue(0x8253A918, 0x825A45B4);
    allocate(call, base);
    if (error && kernel::R32(error) != saved) ppc_st32(base + error, saved);
    return uint32_t(call.r[3]);
}

void GrowTable(PPCContext& ctx, uint8_t* base, BuildingSlots& state, uint32_t limit, uint32_t bytes,
               bool useHeap = false) {
    // Leave 96 MiB for gameplay after rounding, alignment and reserved low pages.
    const auto reserve = (96 + (bytes + kMiB - 1) / kMiB) * kMiB;
    while (state.allocated < limit) {
        if (useHeap ? !HeapHasSpace(bytes) : mem::Query().physical_used > (mem::kPhysicalSize - reserve) / kPage) break;
        const uint32_t address = AllocateSlot(ctx, base, bytes, useHeap);
        if (useHeap) {
            if (!RegisterGeometry(address, bytes)) {
                LOGR("Crackdown world allocation stopped at slot=%u bytes=%u address=%08X", state.allocated, bytes, address);
                break;
            }
        } else if (!ValidBacking(address, bytes)) break;
        const uint32_t entry = state.table + 8 * state.allocated;
        ppc_st32(base + entry, address);
        ppc_st32(base + entry + 4, UINT32_MAX);
        ++state.allocated;
    }
    ppc_st32(base + state.pool + 4, state.allocated);
}
}

bool crackdown::WorldGeometryRange(uint32_t address, uint32_t bytes) {
    if (!bytes || address < mem::kLargeBase || address >= mem::kLargeEnd) return false;
    const auto end = worldEnds[(address - mem::kLargeBase) / kPage].load(std::memory_order_acquire);
    return address < end && bytes <= end - address;
}

// +4648 includes pending admissions. Count distinct groups only after the
// request has completed and the slot still belongs to the same resource.
uint32_t crackdown::InstalledSkylineGroups(const uint8_t* base, uint32_t manager) {
    if (!manager || skyline.manager != manager || !OwnsTable(base, skyline, true)) return 0;
    const auto end = kernel::R32(manager + 2288);
    const auto begin = manager + 2304;
    if (end < begin || end > manager + 2592 || (end & 3)) return 0;
    uint32_t installed = 0;
    for (auto at = begin; at < end; at += 4) {
        const auto group = kernel::R32(at);
        if (!Backed(group, 440) || kernel::R32(group) != ImageValue(0x820DB9D8, 0x820E42A8)) continue;
        const auto phase = kernel::R32(group + 432), request = kernel::R32(group + 436);
        if ((phase != 2 && phase != 3) || !Backed(request, 368) || kernel::R32(request + 364)) continue;
        const auto entry = kernel::R32(request + 280), offset = entry - skyline.table;
        const auto id = kernel::R32(request);
        if (offset >= skyline.allocated * 8 || (offset & 7) || id == UINT32_MAX || id == 0xEEEEEEEE ||
            kernel::R32(entry + 4) != id || !kernel::R32(entry)) continue;
        auto prior = begin;
        while (prior != at && kernel::R32(prior) != group) prior += 4;
        if (prior == at) ++installed;
    }
    return installed;
}

// Serialized CBUF fixups read through physical aliases in multiple walkers.
// Virtual slots only exist under ConfigureRendering's direct draw selector.
// Take the native no-CBUF branch, leaving the unload pointer at +76 null.
void WorldCommandStream(PPCContext& ctx, uint8_t* base) {
    if (!crackdown::NativeWorldStreaming() || !base || ctx.r[10] != 0x43425546) return;
    const auto source = uint32_t(ctx.r[21]), size = uint32_t(ctx.r[4]);
    if (size < 80 || !crackdown::WorldGeometryRange(source, size) || kernel::R32(source + 76)) return;
    ctx.r[10] = 0;
    static std::atomic_flag once{};
    if (!once.test_and_set()) LOGR("Crackdown world direct draw block bytes=%u", size);
}

// Preserve the CPU page at bind time. Clearing the texture object can
// leave its previous fetch live, so recovering it at draw time is too late.
void WorldTextureFetch(PPCContext& ctx, uint8_t* base) {
    if (!crackdown::NativeWorldStreaming() || !base) return;
    const auto texture = uint32_t(ctx.r[5]);
    if (texture < 0x10000 || texture > UINT32_MAX - 52 || (texture & 3)) return;
    auto restore = [&](unsigned reg, uint32_t offset) {
        const auto page = kernel::R32(texture + offset) & ~4095u;
        const auto word = uint32_t(ctx.r[reg]);
        if ((word & ~4095u) != (page & 0x1FFFFFFF) || !crackdown::WorldGeometryRange(page, 4096)) return;
        ctx.r[reg] = page | (word & 4095);
        static std::atomic_flag once{};
        if (!once.test_and_set()) LOGR("Crackdown world texture page=%08X", page);
    };
    restore(3, 32);
    restore(7, 48);
}

// Unpublish before either native release loop can return the buffers to the
// general heap. The guest performs all resource callbacks and frees as usual.
PPC_EXTERN_FUNC(__imp__sub_8253A3D8);
PPC_FUNC(sub_8253A3D8) {
    ForgetGeometry();
    __imp__sub_8253A3D8(ctx, base);
}

PPC_EXTERN_FUNC(__imp__sub_8253A5E8);
PPC_FUNC(sub_8253A5E8) {
    ForgetGeometry();
    __imp__sub_8253A5E8(ctx, base);
}

void ReserveBuildingTable(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[29]);
    if (pool == slots.pool) slots = {};
    if (pool == skyline.pool) skyline = {};
    const bool sky = ctx.r[24] == kSkyNative;
    const auto native = sky ? kSkyNative : kNative;
    // TU6 uses the aligned allocator for the table too. The verified
    // instructions at 825A44EC/F0 set class 57 in r5 and alignment 0 in r4.
    if (ctx.r[3] != 8 * native || ctx.r[4] != ImageValue(57, 0) || ctx.r[24] != native ||
        !BuildingPool(base, pool, sky) || kernel::R32(pool) || kernel::R32(pool + 4) != native) return;
    auto& state = sky ? skyline : slots;
    state = {pool};
    ctx.r[3] = TableBytes(sky);
}

void ConfirmBuildingTable(PPCContext& ctx, uint8_t* base) {
    const bool sky = ctx.r[24] == kSkyNative;
    auto& state = sky ? skyline : slots;
    const auto native = sky ? kSkyNative : kNative;
    const auto bytes = sky ? kSkyBytes : kBytes;
    if (sky && state.pool && state.pool == uint32_t(ctx.r[29]))
        LOGR("Crackdown skyline confirm pool=%08X alignment=%u class=%u",
             state.pool, uint32_t(ctx.r[27]), uint32_t(ctx.r[28]));
    if (!state.pool || state.pool != uint32_t(ctx.r[29]) || ctx.r[24] != native ||
        ctx.r[27] != kPage || ctx.r[28] != BuildingClass(bytes) || !BuildingPool(base, state.pool, sky)) return;
    const auto table = kernel::R32(state.pool);
    if (!Backed(table, TableBytes(sky))) return;
    for (uint32_t i = 0; i < native; ++i) {
        if (!ValidBacking(kernel::R32(table + 8 * i), bytes) ||
            kernel::R32(table + 8 * i + 4) != UINT32_MAX) {
            LOGR("Crackdown building table validation failed at slot=%u, retaining native count", i);
            return;
        }
    }
    state.table = table;
    state.allocated = state.profile = native;
}

void KeepBuildingTableSize(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[31]);
    const bool sky = pool == skyline.pool;
    auto& state = sky ? skyline : slots;
    if (state.pool != pool || !OwnsTable(base, state, sky)) return;
    // 8253A824 skips allocation on re-entry. Keep all backing pointers
    // discoverable by the native release loop even under a smaller profile.
    const auto native = sky ? kSkyNative : kNative;
    state.profile = ctx.r[4] < native ? uint32_t(ctx.r[4]) : native;
    ctx.r[4] = state.allocated;
}

void ExpandBuildingTable(PPCContext& ctx, uint8_t* base) {
    const auto pool = uint32_t(ctx.r[3]), manager = uint32_t(ctx.r[30]);
    if (slots.pool != pool || !OwnsTable(base, slots, false) || ctx.r[11] != slots.allocated ||
        !Backed(manager, kBudget + 4) || manager != kernel::R32(ImageValue(0x82DE4498, 0x82E7B990))) return;
    const auto stack = uint32_t(ctx.r[1]);
    if (!slots.manager && !(stack & 15) && stack >= mem::kStackBase + 0x4000 &&
        stack <= mem::kStackEnd && Backed(stack - 0x4000, 0x4000)) {
        const auto initial = mem::Query().physical_used;
        // Establish all backing pointers before streaming starts. Live LOD
        // changes adjust only the admission limit, never table ownership.
        GrowTable(ctx, base, slots, crackdown::kMaxDetailedBuildingSlots, kBytes);
        if (crackdown::CityDetailExperiment() && slots.profile == kNative &&
            slots.allocated == crackdown::kMaxDetailedBuildingSlots) {
            if (!skyline.manager && skyline.profile == kSkyNative && OwnsTable(base, skyline, true) &&
                Backed(manager, kSkyBudget + 4) && Backed(skyline.table, TableBytes(true))) {
                GrowTable(ctx, base, skyline, kSkyLimit, kSkyBytes);
                skyline.manager = manager;
                LOGR("Crackdown skyline slots=%u pool=%08X table=%08X", skyline.allocated, skyline.pool, skyline.table);
            } else {
                LOGR("Crackdown skyline unchanged pool=%08X table=%08X profile=%u manager=%08X",
                     skyline.pool, skyline.table, skyline.profile, skyline.manager);
            }
            GrowTable(ctx, base, slots, crackdown::kCityDetailedBuildingSlots, kBytes);
            if (crackdown::NativeWorldStreaming() && WorldLayoutMatches() && !kernel::R32(ImageValue(0x82BA9048, 0x82C39720)) &&
                skyline.manager == manager && OwnsTable(base, skyline, true)) {
                GrowTable(ctx, base, skyline, kWorldSkyLimit, kSkyBytes, true);
                GrowTable(ctx, base, slots, crackdown::kWorldDetailedBuildingSlots, kBytes, true);
                LOGR("Crackdown world streaming detail=%u skyline=%u virtual KiB=%u",
                     slots.allocated, skyline.allocated, mem::Query().virtual_committed * 4);
            }
        }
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
    // On a switch to a smaller profile the native lookup copied physical
    // capacity again. Limit requests before the skyline queue runs.
    if (skyline.manager == manager && skyline.profile < kSkyNative &&
        kernel::R32(manager + kSkyBudget) == skyline.allocated && OwnsTable(base, skyline, true))
        ppc_st32(base + manager + kSkyBudget, skyline.profile);
    const auto available = kernel::R32(manager + kBudget);
    const uint32_t extra = slots.profile == kNative && crackdown::DistantTerrainLevel() == 2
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
