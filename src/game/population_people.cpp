#include "population_people.h"
#include "../common/graphics_quality.h"
#include "kernel/kernel.h"

#include <algorithm>

namespace {
using namespace crackdown::people;
constexpr uint32_t stock = 1500, expanded = 1800;
constexpr uint32_t active = 24, nearby = 6024, actors = 9056;
static_assert(expanded % 30 == 0); // 82343B50 scans 30 actor IDs on every call.
static_assert(active + 4 * stock == nearby && actors + 672 * stock == 0xF84E0 && actors + 352 * stock == 0x831E0);

bool PopulationLayoutMatches() {
    constexpr crackdown::people::Site disc[] = {
        {0x82335664, 0x396005DC}, {0x8232F158, 0x387F0018}, {0x8232F16C, 0x387F1788},
        {0x8232F180, 0x387F2360}, {0x8232F1BC, 0x386B855C}, {0x8232F1D0, 0x386B9CD8},
        {0x8232F238, 0x396005DC}, {0x8232F814, 0x395C0018}, {0x823300F0, 0x3BDF25F2},
        {0x823300F8, 0x396005DC}, {0x82330120, 0x396B8772}, {0x82330154, 0x396005DB},
        {0x82330180, 0x396005DB}, {0x82330B88, 0x2F0B05DC}, {0x823315FC, 0x2F0A05DC},
        {0x82331604, 0x397F0018}, {0x8233161C, 0x395F1788}, {0x82331628, 0x807F0018},
        {0x82331638, 0x38FF0018}, {0x82331B8C, 0x38CB0018}, {0x82331B90, 0x38AB0018},
        {0x82330228, 0x3B9F0018}, {0x82330488, 0x3B9F0018}, {0x823303AC, 0x395F1788},
        {0x82330614, 0x395F1788}, {0x82330720, 0x395F1788}, {0x8233030C, 0x392B855C},
        {0x82330668, 0x392B855C}, {0x823309F8, 0x394A9CD8}, {0x82330A58, 0x394A9CD8},
        {0x82330B38, 0x394A855C}, {0x82331764, 0x3BEB855C}, {0x8233185C, 0x394A9CD8},
        {0x82331898, 0x3BAB9CD8}, {0x82331928, 0x394A855C}, {0x82331994, 0x3BEB855C},
        {0x823319F4, 0x394A9CD8}, {0x82331A30, 0x3BAB9CD8}, {0x82331AA0, 0x394A855C},
        {0x82338DF4, 0x3BEB855C}, {0x8233669C, 0x395D178C}, {0x823366B4, 0x395D1788},
        {0x823372D0, 0x38AA1788}, {0x823383B8, 0x39561788}, {0x823383BC, 0x3936178C},
        {0x82342364, 0x3BD91788}, {0x82344958, 0x393D1788}, {0x8232FAF4, 0x395B2360},
        {0x823417E4, 0x39592360}, {0x82343B8C, 0x39462360}, {0x82343C2C, 0x39462600},
        {0x82343CCC, 0x394628A0}, {0x82343D6C, 0x39462B40}, {0x82343E0C, 0x39462DE0},
        {0x82343EBC, 0x2B0B05DC}, {0x8232F138, 0x480064C1}, {0x8232F184, 0x48413CFD},
        {0x8233011C, 0x3BDE02A0}, {0x82330124, 0x7F1E5800}, {0x8233023C, 0x83DC0000},
        {0x823303BC, 0x7FCB512E}, {0x8233044C, 0x817F2340}, {0x82330B3C, 0x7FE9512E},
        {0x82331B94, 0x812B2348}, {0x82331BD8, 0xB128028E}, {0x82333B98, 0x817F0620},
        {0x82333BA4, 0x556B1838}, {0x82333BC8, 0x916100EC}, {0x82333C38, 0x811F0620},
        {0x82343EAC, 0x2F07001E}, {0x8232F608, 0x394A8240},
    };
    constexpr crackdown::people::Site update[] = {
        {0x823640A0, 0x48006751}, {0x823640AC, 0x3BEB8010}, {0x823640C0, 0x387F0018},
        {0x823640D4, 0x387F1788}, {0x823640E4, 0x60A50E80}, {0x823640E8, 0x387F2360},
        {0x823640EC, 0x48468115}, {0x82364124, 0x386B2C60}, {0x82364138, 0x386B43DC},
        {0x823641A0, 0x396005DC}, {0x82364590, 0x396B3080}, {0x8236486C, 0x3BFC2360},
        {0x82364874, 0x396005DC}, {0x82364884, 0x93DF0098}, {0x82364894, 0xB17F0156},
        {0x8236489C, 0x3BFF0160}, {0x823648A0, 0x396B31E0}, {0x823648A4, 0x7F1F5800},
        {0x823648E8, 0x395D0018}, {0x82364BA8, 0x395B2360}, {0x82364BAC, 0x1D6B0160},
        {0x823651B4, 0x396005DB}, {0x823651E0, 0x396005DB}, {0x82365294, 0x3B9F0018},
        {0x823652A0, 0x83DC0000}, {0x823653AC, 0x392B2C60}, {0x8236544C, 0x395F1788},
        {0x82365458, 0x7FCB512E}, {0x82365548, 0x817F2340}, {0x82365574, 0x3B1F0018},
        {0x82365724, 0x395F1788}, {0x823657D8, 0x392B2C60}, {0x82365894, 0x395F1788},
        {0x82365BC0, 0x394A43DC}, {0x82365C20, 0x394A43DC}, {0x82365D00, 0x394A2C60},
        {0x82365D04, 0x7FE9512E}, {0x82365D4C, 0x2F0B05DC}, {0x8236679C, 0x2F0A05DC},
        {0x823667A4, 0x395F0018}, {0x823667E0, 0x397F1788}, {0x823667E4, 0x7F0A5800},
        {0x823667EC, 0x807F0018}, {0x823667FC, 0x38FF0018}, {0x82366A6C, 0x3BEB2C60},
        {0x82366B64, 0x394A43DC}, {0x82366BA0, 0x3BAB43DC}, {0x82366C30, 0x394A2C60},
        {0x82366C9C, 0x3BEB2C60}, {0x82366CFC, 0x394A43DC}, {0x82366D38, 0x3BAB43DC},
        {0x82366DA8, 0x394A2C60}, {0x82366EB8, 0x38CB0018}, {0x82366EBC, 0x38AB0018},
        {0x82366EC0, 0x812B2348}, {0x82366F04, 0xB1280152}, {0x82368DEC, 0x817F0620},
        {0x82368E0C, 0x55631838}, {0x82368E10, 0x480575B1}, {0x82368E5C, 0x811F0620},
        {0x8236A870, 0x396005DC}, {0x8236B89C, 0x395D178C}, {0x8236B8B4, 0x395D1788},
        {0x8236C4E8, 0x38AA1788}, {0x8236D5BC, 0x395E1788}, {0x8236D5C0, 0x393E178C},
        {0x8236E07C, 0x3BEB2C60}, {0x82376B34, 0x39592360}, {0x82376B44, 0x1D6B0160},
        {0x82377710, 0x3BD91788}, {0x82379224, 0x39462360}, {0x823792C4, 0x394624C0},
        {0x82379364, 0x39462620}, {0x82379404, 0x39462780}, {0x823794A4, 0x394628E0},
        {0x82379544, 0x2F07001E}, {0x82379554, 0x2B0B05DC}, {0x8237A000, 0x393D1788},
    };
    return crackdown::people::Matches(disc, update);
}

// Queue counters and animation ownership remain in the original structure.
// The nearby list holds pointers and prefetches one beyond the last entry.
struct Tables {
    uint32_t capacity = stock;
    uint32_t activeList = Pool() + active;
    uint32_t nearList = Pool() + nearby;
    uint32_t actorList = Pool() + actors;
    uint32_t drawList = Pool() + DrawOffset();
    uint32_t secondaryList = drawList + stock * 4 + 12;
};

const Tables& Population() {
    // Allocate once before the grid constructor. Never move a live actor when
    // the player changes the distance setting or restarts a mission.
    static const Tables tables = [] {
        if (!PopulationLayoutMatches()) return Tables{};
        constexpr uint32_t list = 4 * expanded;
        const uint32_t size = 4 * list + 32 + Stride() * expanded;
        uint32_t address = 0, bytes = size;
        if (mem::AllocateVirtual(address, bytes, mem::kMemReserve | mem::kMemCommit | mem::kMemTopDown, 4) ||
            !address || bytes < size || (address & 15) || address > 0x7FFFFFFFu - size) {
            if (address) mem::FreeVirtual(address, bytes, mem::kMemRelease);
            LOGR("Crackdown pedestrian storage unavailable, retaining native slots");
            return Tables{};
        }
        const Tables t{expanded, address, address + list, address + 2 * list + 32,
                       address + size - 2 * list, address + size - list};
        LOGR("Crackdown pedestrian slots=%u active=%08X actors=%08X queue=%08X",
             t.capacity, t.activeList, t.actorList, t.drawList);
        return t;
    }();
    return tables;
}

void Table(uint64_t& value) {
    const auto& t = Population();
    if (t.capacity == stock) return;
    const uint32_t offset = uint32_t(value) - Pool(), stride = Stride();
    // The disc walks the index field. TU6 walks the start of each actor.
    const uint32_t index = crackdown::ImageValue(658, 0);
    if (offset == active) value = t.activeList;
    else if (offset == nearby || offset == nearby + 4) value = t.nearList + (offset - nearby);
    else if (offset == DrawOffset()) value = t.drawList;
    else if (offset == DrawOffset() + stock * 4 + 12) value = t.secondaryList;
    else if (offset == actors + (stock - 1) * stride) value = t.actorList + (t.capacity - 1) * stride;
    else if (offset == actors + stock * stride + index) value = t.actorList + t.capacity * stride + index;
    else if (offset == actors + index || offset == actors || offset == actors + stride ||
             offset == actors + 2 * stride || offset == actors + 3 * stride || offset == actors + 4 * stride)
        value = t.actorList + (offset - actors);
}

uint32_t AdmissionLimit() {
    return crackdown::ViewDistanceLevel() == 2 ? Population().capacity : stock;
}
}

namespace crackdown {
uint32_t PedestrianCapacity() { return Population().capacity; }
uint32_t PedestrianActive() { return Population().activeList; }
uint32_t PedestrianActors() { return Population().actorList; }
uint32_t PedestrianDrawQueue() { return Population().drawList; }
}

void ClearPedestrianTable(PPCContext& ctx, uint8_t*) {
    const auto& t = Population();
    if (t.capacity == stock) return;
    const auto original = ctx.r[3];
    Table(ctx.r[3]);
    if (original == ctx.r[3]) return;
    ctx.r[5] = uint32_t(ctx.r[3]) == t.actorList ? t.capacity * Stride() : t.capacity * 4;
}

void PedestrianSlotCount(PPCContext& ctx, uint8_t*) {
    if (Population().capacity != stock) ctx.r[11] = expanded;
}
void PedestrianQueueTail(PPCContext& ctx, uint8_t*) {
    if (Population().capacity != stock) ctx.r[11] = expanded - 1;
}

void PedestrianAdmission(PPCContext& ctx, uint8_t*) {
    if (AdmissionLimit() != stock) ctx.cr[6] = ppc_cmps(int32_t(ctx.r[11]), int32_t(expanded), ctx.xer_so);
}
void PedestrianReplacement(PPCContext& ctx, uint8_t*) {
    if (AdmissionLimit() != stock) ctx.cr[6] = ppc_cmps(int32_t(ctx.r[10]), int32_t(expanded), ctx.xer_so);
}
void PedestrianSweepLimit(PPCContext& ctx, uint8_t*) {
    if (Population().capacity != stock) ctx.cr[6] = ppc_cmpu(uint32_t(ctx.r[11]), expanded, ctx.xer_so);
}

// Lowering the live setting stops extra spawns. Forced replacements must
// search only actual occupants while the existing crowd drains naturally.
void PedestrianActiveEnd(PPCContext& ctx, uint8_t*) {
    const auto& t = Population();
    if (t.capacity != stock)
        ctx.r[crackdown::ImageValue(10, 11)] = t.activeList + 4 * std::min(t.capacity, kernel::R32(Pool() + 9024));
}

void PedestrianFirstActive(PPCContext& ctx, uint8_t*) {
    const auto& t = Population();
    if (t.capacity != stock) ctx.r[3] = kernel::R32(t.activeList);
}

void PedestrianLastActor(PPCContext& ctx, uint8_t*) { Table(ctx.r[crackdown::ImageValue(10, 11)]); }
void PedestrianActorStart(PPCContext& ctx, uint8_t*) { Table(ctx.r[crackdown::ImageValue(30, 31)]); }
void PedestrianActiveStart(PPCContext& ctx, uint8_t*) { Table(ctx.r[crackdown::ImageValue(11, 10)]); }
void PedestrianMultiFocus(PPCContext& ctx, uint8_t*) { Table(ctx.r[crackdown::ImageValue(28, 24)]); }
void PedestrianTableR5(PPCContext& ctx, uint8_t*) { Table(ctx.r[5]); }
void PedestrianTableR6(PPCContext& ctx, uint8_t*) { Table(ctx.r[6]); }
void PedestrianTableR7(PPCContext& ctx, uint8_t*) { Table(ctx.r[7]); }
void PedestrianTableR9(PPCContext& ctx, uint8_t*) { Table(ctx.r[9]); }
void PedestrianTableR10(PPCContext& ctx, uint8_t*) { Table(ctx.r[10]); }
void PedestrianTableR11(PPCContext& ctx, uint8_t*) { Table(ctx.r[11]); }
void PedestrianTableR28(PPCContext& ctx, uint8_t*) { Table(ctx.r[28]); }
void PedestrianTableR29(PPCContext& ctx, uint8_t*) { Table(ctx.r[29]); }
void PedestrianTableR30(PPCContext& ctx, uint8_t*) { Table(ctx.r[30]); }
void PedestrianTableR31(PPCContext& ctx, uint8_t*) { Table(ctx.r[31]); }
