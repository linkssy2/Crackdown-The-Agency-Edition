#include "population_traffic.h"
#include "../common/graphics_quality.h"
#include "kernel/kernel.h"

using crackdown::ImageValue;

namespace {
using namespace crackdown::traffic;

uint32_t AllocateTraffic() {
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
        image.entry != ImageValue(0x82745DA8, 0x827CF278)) return 0;
    // Keep the entire layout native if even one producer or consumer differs.
    constexpr crackdown::traffic::TrafficSite checks[] = {
        {0x823357C0, 0x396003E8, 0x8236A9E4, 0x396003E8},
        {0x823357C4, 0x91610054, 0x8236A9E8, 0x91610054},
        {0x82333874, 0x915F0620, 0x82368B44, 0x915F0620},
        {0x82333BA4, 0x556B1838, 0x82368E0C, 0x55631838},
        {0x82333BFC, 0x817F0620, 0x82368E5C, 0x811F0620},
        {0x82332A28, 0x387F0FC0, 0x82367CC8, 0x387F0FC0},
        {0x82332A64, 0x396003E8, 0x82367D04, 0x396003E8},
        {0x82332AAC, 0x396003E8, 0x82367D4C, 0x396003E8},
        {0x82332AB8, 0x48000199, 0x82367D58, 0x48000199},
        {0x82332AC4, 0x396B62C0, 0x82367D64, 0x396BA740},
        {0x82332AC8, 0x7F035800, 0x82367D68, 0x7F035800},
        {0x82332AE8, 0x396B60E0, 0x82367D88, 0x396BA590},
        {0x82332B1C, 0x7D7F512E, 0x82367DBC, 0x7D7F512E},
        {0x82332C60, 0x392B0020, 0x82367F00, 0x392B0020},
        {0x82332C74, 0x7C6A492E, 0x82367F14, 0x7C6A492E},
        {0x82332F9C, 0x3B9E0020, 0x8236825C, 0x3B9E0020},
        {0x82332FA0, 0x3BBE0048, 0x82368260, 0x3BBE0048},
        {0x8233332C, 0x2F0903E8, 0x823685EC, 0x2F0903E8},
        {0x82333330, 0x4098011C, 0x823685F0, 0x4098011C},
        {0x82333334, 0x817E001C, 0x823685F4, 0x817E001C},
        {0x82333338, 0x38FE0020, 0x823685F8, 0x38FE0020},
        {0x82333650, 0x38EB0020, 0x82368918, 0x38EB0020},
        {0x82333654, 0x38AB0020, 0x8236891C, 0x38AB0020},
        {0x823332AC, 0x394A6304, 0x82368568, 0x394AA784},
        {0x823332E4, 0x394A72A0, 0x823685A0, 0x394AB720},
        {0x82331D7C, 0x3BEB7278, 0x823670AC, 0x3BEBB6F8},
        {0x82331DD0, 0x3BEB6354, 0x823670FC, 0x3BEBA7D4},
        {0x82331E24, 0x3BEB632C, 0x8236714C, 0x3BEBA7AC},
        {0x823BE0EC, 0x3BEB6444, 0x823FEEF8, 0x3BEBA8C4},
        {0x823BE13C, 0x3BEB7160, 0x823FEF44, 0x3BEBB5E0},
        {0x82B19290, 0x3BC003E7, 0x82BA0AB8, 0x3BC003E7},
        {0x82B192BC, 0x4B6237B5, 0x82BA0AE4, 0x4B5AC5D5},
        {0x821A0C30, 0x3D608207, 0x8214CA98, 0x3D608207},
        {0x820722DC, 0x00000000, 0x820725DC, 0x00000000},
    };
    for (const auto& check : checks) {
        const auto pc = ImageValue(check.pc, check.updatePc);
        if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(check.word, check.updateWord)) return 0;
    }

    // The static car constructor only clears the links and five vectors.
    // Zero-filled guest storage gives all cars the same initial state before
    // the title assigns their own pointers, materials and free-list indices.
    const uint32_t bytes = QueueOffset() + (expanded + 80) * 4;
    uint32_t address = 0, size = bytes;
    if (mem::AllocateVirtual(address, size, mem::kMemReserve | mem::kMemCommit | mem::kMemTopDown, 4) ||
        !address || size < bytes || (address & 15) || address > 0x7FFFFFFFu - bytes) {
        if (address) mem::FreeVirtual(address, size, mem::kMemRelease);
        return 0;
    }
    return address;
}
}

void PrepareTrafficGrid(PPCContext& ctx, uint8_t*) {
    static const auto address = AllocateTraffic();
    storage.store(address, std::memory_order_relaxed);
    if (!address) return;
    ctx.r[11] = Capacity();
    LOGR("Crackdown traffic slots=%u actors=%08X table=%08X queue=%08X", Capacity(), Actors(), Table(), Queue());
}

// These run after the native instructions. TU6 uses 432-byte cars and a
// different pool. Keep the guest results whenever relocation is inactive.
void TrafficSlotCount(PPCContext& ctx, uint8_t*) { if (Storage()) ctx.r[11] = expanded; }
void TrafficActorStart(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[3] = a; }
void TrafficActorEnd(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[11] = a + expanded * Stride(); }
void TrafficActorLast(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[11] = a + (expanded - 1) * Stride(); }
void TrafficSetupTable(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[9] = a + TableOffset(); }
void TrafficSpawnTable(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[7] = a + TableOffset(); }
void TrafficRetireTable(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[5] = ctx.r[7] = a + TableOffset(); }
void TrafficUpdateTable(PPCContext& ctx, uint8_t*) {
    const auto a = Storage();
    if (!a) return;
    ctx.r[28] = a + TableOffset();
    ctx.r[29] = ctx.r[28] + 40;
}

bool AdmitExtraTraffic(PPCContext& ctx, uint8_t*) {
    const uint32_t n = uint32_t(ctx.r[9]), pool = Pool();
    if (n < original || n >= expanded || crackdown::ViewDistanceLevel() != 2 ||
        uint32_t(ctx.r[30]) != pool || !Storage()) return false;
    return kernel::R32(pool + 16) == expanded && kernel::R32(pool + 28) == n &&
           kernel::R32(pool + 24) == expanded - n;
}

void TrafficQueueStart(PPCContext& ctx, uint8_t*) { if (auto a = Storage()) ctx.r[10] = a + QueueOffset(); }
void TrafficQueueLast(PPCContext& ctx, uint8_t*) {
    if (auto a = Storage()) ctx.r[10] = a + QueueOffset() + (expanded - 1) * 4;
}
void TrafficQueueReader(PPCContext& ctx, uint8_t*) {
    const auto a = Storage();
    if (!a) return;
    // Readers use different prefetch offsets. Preserve each displacement.
    const uint32_t from = uint32_t(ctx.r[31]) - NativeQueue();
    // Reverse readers start 40 or 320 bytes before the last slot.
    const bool reverse = from >= (original - 1) * 4 - 320;
    ctx.r[31] = a + QueueOffset() + from + (reverse ? (expanded - original) * 4 : 0);
}
