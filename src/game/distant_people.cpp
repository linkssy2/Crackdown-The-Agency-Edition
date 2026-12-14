#include "../common/graphics_quality.h"
#include "kernel/kernel.h"
#include "population_people.h"

#include <bit>
#include <cmath>
#include <cstring>

PPC_EXTERN_FUNC(__imp__sub_82330888);

namespace {
using crackdown::ImageValue;
using namespace crackdown::people;
constexpr uint32_t kAnimations = 200, kSkinBytes = 2640;
uint32_t Skins() { return Pool() + ImageValue(0xFB580, 0x95C80); }
uint32_t Owners() { return Skins() + kAnimations * kSkinBytes; }
uint32_t Count() { return Owners() + kAnimations * 4; }
uint32_t FocusCount() { return Pool() + ImageValue(0xFB538, 0x95C38); }

bool VerifiedCrowd() {
    static const bool verified = [] {
        constexpr crackdown::people::Site disc[] = {
            {0x8233011C, 0x3BDE02A0}, {0x82330148, 0x614A8550}, {0x823301E0, 0x2B0B0001},
            {0x8233023C, 0x83DC0000}, {0x82330B3C, 0x7FE9512E}, {0x82330B48, 0x614A8550},
            {0x82330248, 0x48000F51}, {0x8233027C, 0xFF0DE800}, {0x82330280, 0x40990028},
            {0x82330284, 0x616B0030}, {0x82330290, 0x480018B9}, {0x823302A8, 0xEC0D06B2},
            {0x823302B0, 0xFF00F800}, {0x823302D4, 0x4800A575}, {0x823302F4, 0x419A0070},
            {0x8233032C, 0x7FCB492E}, {0x823311AC, 0x817F00B0}, {0x82331BAC, 0x912B2340},
            {0x82333C04, 0x915F0570}, {0x823341CC, 0xB0EA0000}, {0x823351C8, 0xB17E0000},
            {0x82330364, 0x817E021C}, {0x82330374, 0x816B0014}, {0x82330384, 0x917E0220},
            {0x823303E8, 0x2B0B00C8}, {0x82330408, 0x38EAC400}, {0x8233040C, 0x1D4B0A50},
            {0x82330410, 0x7FC8392E}, {0x82330428, 0x3929B580}, {0x82330440, 0x917E024C},
            {0x82330444, 0x917E0234}, {0x82330448, 0x48000441}, {0x823307D4, 0x3D60000F},
            {0x823308AC, 0x83BF0220}, {0x823308EC, 0xA39D000E}, {0x82330B18, 0x4800AE31},
            {0x82330DF8, 0x92FF0248}, {0x82339124, 0x817C0000}, {0x82339178, 0x817C0004},
            {0x823303F0, 0x7FC3F378}, {0x823303F4, 0x48001845}, {0x8233043C, 0x7FC3F378},
            {0x82331CDC, 0x7C69412E}, {0x82331CE0, 0x394AB580},
        };
        constexpr crackdown::people::Site update[] = {
            {0x8236489C, 0x3BFF0160}, {0x823651A8, 0x614A2C54}, {0x82365234, 0x822BA92C},
            {0x82365248, 0x820BA934}, {0x82365264, 0x2B0B0001}, {0x823652A0, 0x83DC0000},
            {0x823652AC, 0x48001095}, {0x82365304, 0x80C10070}, {0x82365308, 0x7F068800},
            {0x8236530C, 0x40990028}, {0x82365310, 0x616B0030}, {0x8236531C, 0x48001B2D},
            {0x82365334, 0xC0010070}, {0x8236533C, 0xEC0007F2}, {0x82365348, 0x7F0A8000},
            {0x8236536C, 0x4800A715}, {0x82365384, 0xA17E0140}, {0x82365394, 0x419A0070},
            {0x823653AC, 0x392B2C60}, {0x823653CC, 0x7FCB492E}, {0x82365404, 0x817E0100},
            {0x82365414, 0x816B0014}, {0x82365424, 0x917E0104}, {0x823654DC, 0x616B6E20},
            {0x823654E4, 0x2B0B00C8}, {0x823654EC, 0x7FC3F378}, {0x823654F0, 0x48001A79},
            {0x82365504, 0x38EA6B00}, {0x82365508, 0x1D4B0A50}, {0x8236550C, 0x7FC8392E},
            {0x82365524, 0x39295C80}, {0x82365538, 0x7FC3F378}, {0x8236553C, 0x917E0130},
            {0x82365540, 0x917E0118}, {0x82365544, 0x4800050D}, {0x823659A4, 0x3D600009},
            {0x823659A8, 0x616B5C38}, {0x82365A74, 0x83BF0104}, {0x82365A78, 0x3BDF0108},
            {0x82365A80, 0x93E100D4}, {0x82365AB4, 0xA39D000E}, {0x82365C6C, 0xC1BF00B8},
            {0x82365CE0, 0x4800AEA1}, {0x82365D04, 0x7FE9512E}, {0x82365D10, 0x614A2C54},
            {0x82365DE4, 0x3B1F00BC}, {0x82365DF4, 0xB17F0154}, {0x82365E10, 0x3B9F00F4},
            {0x82365F00, 0x9AFF0159}, {0x82365F04, 0x9AFF0143}, {0x82365F5C, 0x93FF00F8},
            {0x82365F7C, 0x911F0120}, {0x82365F84, 0x913F0124}, {0x82365FA0, 0x931F012C},
            {0x82366354, 0x817F009C}, {0x82366ED8, 0x912B2340}, {0x82366EE8, 0xA12A0152},
            {0x8236700C, 0x7C69412E}, {0x82367010, 0x394A5C80}, {0x82368B78, 0xD1BF0628},
            {0x82368B7C, 0xD19F0630}, {0x82368E28, 0x913F0570}, {0x823693EC, 0xB0EA0000},
            {0x8236A3C8, 0xB17E0000}, {0x8236E3AC, 0x817C0000}, {0x8236E400, 0x817C0004},
        };
        return crackdown::people::Matches(disc, update);
    }();
    return verified;
}

bool Backed(uint32_t address, uint32_t bytes) {
    if (!address || (address & 3) || !bytes || bytes > mem::kPage ||
        address > UINT32_MAX - (bytes - 1) || !mem::IsCommitted(address)) return false;
    const uint32_t last = address + bytes - 1;
    return address / mem::kPage == last / mem::kPage || mem::IsCommitted(last);
}

bool VerifiedPalette() {
    static const bool verified = [] {
        if (!VerifiedCrowd()) return false;
        constexpr crackdown::people::Site disc[] = {
            {0x8233B964, 0x3BEB8D00}, {0x8233B970, 0x39010460}, {0x8233B980, 0x3B0100A0},
            {0x8233B9A4, 0x1D7B00BE}, {0x8233B9AC, 0x3AEB02DE}, {0x8233B9B0, 0x3B2B0319},
            {0x8233BC74, 0x39600001}, {0x8233BC84, 0x7D4A4A14}, {0x8233BC88, 0x40980194},
            {0x8233BC98, 0x154031D1}, {0x8233BCB0, 0x7D2BC8AE}, {0x8233BD38, 0x7D0BB8AE},
            {0x8233BD44, 0x154031D1}, {0x8233BDA8, 0x7DA0E1CE}, {0x8233BDAC, 0x7F86E214},
            {0x8233BDE0, 0x3B180040}, {0x8233BDF0, 0x3918FFC0}, {0x8233BE18, 0x4198FE74},
        };
        constexpr crackdown::people::Site update[] = {
            {0x82370B90, 0x9421DB40}, {0x82370B9C, 0x3BEBDB70}, {0x82370BA8, 0x39010460},
            {0x82370BB8, 0x3B0100A0}, {0x82370BDC, 0x1D7B00BE}, {0x82370BE4, 0x3AEB02DE},
            {0x82370BE8, 0x3B2B0319}, {0x82370EAC, 0x39600001}, {0x82370EBC, 0x7D4A4A14},
            {0x82370EC0, 0x40980194}, {0x82370ED0, 0x154031D1}, {0x82370EE8, 0x7D2BC8AE},
            {0x82370F70, 0x7D0BB8AE}, {0x82370F7C, 0x154031D1}, {0x82370FE0, 0x7DA0E1CE},
            {0x82370FE4, 0x7F86E214}, {0x82371018, 0x3B180040}, {0x82371028, 0x3918FFC0},
            {0x82371050, 0x4198FE74},
        };
        return crackdown::people::Matches(disc, update);
    }();
    return verified;
}

struct PaletteRows {
    PPCVec x, y, z;

    void Store(uint8_t* base, uint32_t at) const {
        ppc_stvx(base, at, x);
        ppc_stvx(base, at + 16, y);
        ppc_stvx(base, at + 32, z);
    }

    bool Finite() const {
        const auto exponent = PPCu32x4{} + 0x7F800000u;
        auto special = [&](PPCVec v) { return ((PPCu32x4)v & exponent) == exponent; };
        return !__builtin_ia32_movmskps((PPCf32x4)(special(x) | special(y) | special(z)));
    }
};

// 8233BC8C..8233BD9C forms each row from four replicated vmsum4fp
// results. Transpose the four inputs once and evaluate all columns together.
struct PaletteMatrix {
    PPCf32x4 x, y, z, w;

    [[clang::always_inline]] PaletteMatrix(uint8_t* base, uint32_t at) {
        const auto a = (PPCf32x4)ppc_lvx(base, at + 48), b = (PPCf32x4)ppc_lvx(base, at + 32);
        const auto c = (PPCf32x4)ppc_lvx(base, at + 16), d = (PPCf32x4)ppc_lvx(base, at);
        const auto ab = __builtin_shufflevector(a, b, 0, 4, 1, 5);
        const auto cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
        const auto ef = __builtin_shufflevector(a, b, 2, 6, 3, 7);
        const auto gh = __builtin_shufflevector(c, d, 2, 6, 3, 7);
        x = __builtin_shufflevector(ab, cd, 0, 1, 4, 5);
        y = __builtin_shufflevector(ab, cd, 2, 3, 6, 7);
        z = __builtin_shufflevector(ef, gh, 0, 1, 4, 5);
        w = __builtin_shufflevector(ef, gh, 2, 3, 6, 7);
    }

    PPCVec Dot(PPCVec row) const {
#pragma clang fp contract(off)
        // Preserve DPPS pairwise rounding, including on FMA hosts.
        const auto v = (PPCf32x4)row;
        return (PPCVec)((x * v[0] + y * v[1]) + (z * v[2] + w * v[3]));
    }

    [[clang::always_inline]] PaletteRows Apply(PaletteRows rows) const { return {Dot(rows.x), Dot(rows.y), Dot(rows.z)}; }
};

uint32_t ExtraSkin(uint32_t actor) {
    const uint32_t offset = actor - crackdown::PedestrianActors();
    static const uint32_t capacity = crackdown::PedestrianCapacity();
    if (offset >= capacity * Stride() || offset % Stride()) return 0;
    // Keep one guest palette per actor slot for the lifetime of this title.
    // The native owner table and 200-entry replacement cache never see it.
    static const uint32_t extra = [] {
        uint32_t address = 0, bytes = capacity * kSkinBytes;
        if (mem::AllocateVirtual(address, bytes, mem::kMemReserve | mem::kMemCommit | mem::kMemTopDown, 4)) {
            if (address) mem::FreeVirtual(address, bytes, mem::kMemRelease);
            LOGR("Crackdown pedestrian overflow unavailable, keeping native budget");
            return 0u;
        }
        LOGR("Crackdown pedestrian overflow reserved=%u slots=%u", bytes, capacity);
        return address;
    }();
    const uint32_t skin = extra + (offset / Stride()) * kSkinBytes;
    return extra && Backed(skin, kSkinBytes) ? skin : 0;
}

bool ResidentMesh(uint32_t mesh) {
    if (!Backed(mesh, 16)) return false;
    for (auto offset : {8u, 12u}) {
        const auto stream = kernel::R32(mesh + offset);
        if (!Backed(stream, 8) || !kernel::R32(stream + 4) || !Backed(kernel::R32(stream), 32)) return false;
    }
    return true;
}

uint32_t BestSkin(uint32_t actor) {
    const uint32_t slot = actor - crackdown::PedestrianActors();
    // The draw record is embedded at +528 on disc and +244 on TU6.
    const auto record = actor + ImageValue(528, 244);
    if (slot >= crackdown::PedestrianCapacity() * Stride() || slot % Stride() || !Backed(actor, Stride()) ||
        kernel::R32(record + 4) != actor || kernel::R32(record + 56) != actor + ImageValue(232, 188) ||
        !Backed(kernel::R32(record + 8), 52) || !Backed(kernel::R32(record + 44), 8) ||
        !Backed(kernel::R32(record + 48), 4)) return 0;
    // 8233B948 reads one 64-byte matrix per joint and writes 48-byte rows.
    // The animation loop at 82330AC0 needs a positive clip period to progress.
    const auto rig = kernel::R32(record + 44), joints = kernel::R32(rig);
    const float period = ppc_ldf32(kernel::g_base + kernel::R32(record + 48));
    if (joints < 3 || joints > kSkinBytes / 48 || !Backed(kernel::R32(rig + 4), joints * 64) ||
        !std::isfinite(period) || period <= 0.f) return 0;
    // The title walks the chain from the coarsest mesh to the nearest.
    // Only tiers 1–3 use the skinned draw queue in 82330888.
    uint32_t nodes[3]{};
    uint32_t node = kernel::R32(record + 12);
    for (unsigned tier = 5; tier; --tier) {
        if (!Backed(node, 24) || kernel::R16(node + 14) != tier) return 0;
        if (tier <= 3) nodes[tier - 1] = node;
        node = kernel::R32(node + 20);
    }
    for (const auto candidate : nodes) {
        const auto extra = kernel::R32(candidate + 4);
        if (Backed(kernel::R32(candidate + 8), 8) && ResidentMesh(kernel::R32(candidate)) &&
            (!extra || ResidentMesh(extra))) return candidate;
    }
    return 0;
}

bool GridHasReserve() {
    const auto kGrid = ImageValue(0x82D7C620, 0x82E0F900);
    if (kernel::R32(kGrid + 16) != 1) return false;
    const uint32_t grid = kernel::R32(kGrid), slots = crackdown::PedestrianCapacity();
    if (!Backed(grid, 1668) || kernel::R32(grid + 1568) != slots ||
        kernel::R16(grid + 1546) != 1 || kernel::R16(grid + 1548) != 1 ||
        ppc_ldf32(kernel::g_base + grid + 1576) != 580.f ||
        ppc_ldf32(kernel::g_base + grid + 1584) != 50.f) return false;
    // One eight-byte membership node per actor. Check the spare list still
    // belongs to this grid. Retention never takes a node or creates a cell.
    const uint32_t nodes = kernel::R32(grid + 1392), spare = kernel::R32(grid + 1396);
    auto freeNode = [nodes, slots](uint32_t node) {
        return nodes && node >= nodes && node - nodes < slots * 8 && !((node - nodes) & 7) &&
               Backed(node, 8) && !kernel::R32(node);
    };
    return freeNode(spare) && kernel::R32(spare + 4) != spare && freeNode(kernel::R32(spare + 4));
}
}

void BuildPedestrianPalette(PPCContext& ctx, uint8_t* base) {
    auto& r = ctx.r;
    const auto hierarchy = ImageValue(0x83058D00, 0x8307DB70);
    constexpr uint32_t hierarchyBytes = 1418, frameBytes = 9408;
    if (!base || base != kernel::g_base || crackdown::DistantLodLevel() != 2 || !VerifiedPalette() ||
        r[11] != 1 || r[22] < 3 || r[22] > kSkinBytes / 48 || r[27] < 1 || r[27] > 3 ||
        r[1] > mem::kPhysical64k - frameBytes || r[28] > mem::kPhysical64k - kSkinBytes ||
        r[29] > UINT32_MAX - 55 * 64 || r[10] != r[1] + 1184 || r[24] != r[1] + 160 ||
        ((r[10] | r[24] | r[28] | r[29]) & 15)) return;

    const uint32_t frame = uint32_t(r[1]), tier = uint32_t(r[27]), count = uint32_t(r[22]);
    const uint32_t ops = hierarchy + 190 * tier + 734, steps = ops + 59;
    const uint32_t poseBytes = (count - 1) * 64, outputBytes = (count - 1) * 48;
    uint32_t stack = uint32_t(r[24]), pose = uint32_t(r[10]), bind = uint32_t(r[29]), out = uint32_t(r[28]);
    if (uint32_t(r[23]) != ops || uint32_t(r[25]) != steps ||
        !Backed(hierarchy, hierarchyBytes) || !Backed(frame + 9400, 4) ||
        kernel::R32(frame + 9400) != ImageValue(0x82330B1C, 0x82365CE4) || !Backed(stack, 960) ||
        !Backed(pose, poseBytes) || !Backed(bind, poseBytes) || !Backed(out, outputBytes)) return;

    // Both writes are in virtual storage. Reject overlaps with the hierarchy,
    // the binding matrices or the guest frame before changing any bytes.
    auto overlaps = [](uint32_t a, uint32_t sizeA, uint32_t b, uint32_t sizeB) {
        return a < b + sizeB && b < a + sizeA;
    };
    if (overlaps(frame, frameBytes, out, outputBytes) || overlaps(frame, frameBytes, bind, poseBytes) ||
        overlaps(frame, frameBytes, hierarchy, hierarchyBytes) || overlaps(out, outputBytes, bind, poseBytes) ||
        overlaps(out, outputBytes, hierarchy, hierarchyBytes)) return;

    PaletteRows rows{ctx.v[38], ctx.v[40], ctx.v[39]};
    uint32_t joint = 1;
    for (;;) {
        // The final iteration stays in the title to reproduce its scratch
        // registers and branch state. Resume earlier on unexpected input.
        const auto step = base[steps + joint], op = base[ops + joint];
        if (!step || joint + step >= count || op > 3 || (op == 1 && stack == frame + 160) ||
            (op == 2 && stack >= frame + 1120)) break;
        const auto local = PaletteMatrix(base, pose).Apply(rows);
        const auto result = PaletteMatrix(base, bind).Apply(local);
        if (!result.Finite()) break; // Let the original dot products select NaN payloads.
        result.Store(base, out);
        if (op == 1) {
            stack -= 64;
            rows = {ppc_lvx(base, stack), ppc_lvx(base, stack + 16), ppc_lvx(base, stack + 32)};
        } else {
            if (op == 2) {
                rows.Store(base, stack);
                stack += 64;
            }
            if (op != 3) rows = local;
        }
        joint += step;
        pose += step * 64;
        bind += step * 64;
        out += step * 48;
    }
    if (joint == 1) return;
    r[11] = joint;
    r[24] = stack;
    r[10] = pose;
    r[29] = bind;
    r[28] = out;
    ctx.v[38] = rows.x;
    ctx.v[40] = rows.y;
    ctx.v[39] = rows.z;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown pedestrian palette tier=%u joints=%u resume=%u", tier, count, joint);
}

void ChoosePedestrianLod(PPCContext& ctx, uint8_t* base) {
    if (crackdown::DistantLodLevel() != 2 || !base || uint32_t(ctx.r[31]) != Pool() ||
        !VerifiedCrowd()) return;
    const auto original = uint32_t(ctx.r[11]);
    if (!Backed(original, 24) || kernel::R16(original + 14) <= 1) return;
    const auto actor = uint32_t(ctx.r[30]);
    if (kernel::R32(Count()) >= kAnimations && !ExtraSkin(actor)) return;
    const auto selected = BestSkin(actor);
    if (!selected || kernel::R16(selected + 14) >= kernel::R16(original + 14)) return;
    ctx.r[11] = selected;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown pedestrian LOD native=%u selected=%u", unsigned(kernel::R16(original + 14)),
             unsigned(kernel::R16(selected + 14)));
}

bool ClaimPedestrianOverflow(PPCContext& ctx, uint8_t* base) {
    if (crackdown::DistantLodLevel() != 2 || !base || uint32_t(ctx.r[31]) != Pool() ||
        uint32_t(ctx.r[11]) != kAnimations || !VerifiedCrowd() || kernel::R32(Count()) != kAnimations)
        return false;
    const auto skin = ExtraSkin(uint32_t(ctx.r[30]));
    if (!skin) return false;
    ctx.r[11] = skin;
    return true;
}

void UpgradePedestrianProxies(PPCContext& ctx, uint8_t* base) {
    if (crackdown::DistantLodLevel() != 2 || !base || uint32_t(ctx.r[31]) != Pool() ||
        !VerifiedCrowd() || kernel::R32(FocusCount()) != 1) return;
    const auto draw = Pool() + DrawOffset();
    const uint32_t used = kernel::R32(Count()), proxies = kernel::R32(draw - 4);
    const uint32_t front = kernel::R32(draw - 12), active = kernel::R32(Pool() + 9024);
    const uint32_t slots = crackdown::PedestrianCapacity();
    if (used > kAnimations || !proxies || active > slots || proxies > active || used + proxies > active ||
        (used < kAnimations && front > used) || front > active - proxies ||
        kernel::R32(draw - 8) != slots - proxies - 1) return;

    // Use unclaimed native slots first, then the private per-actor palette.
    // The title's skinning code appends to the front of the same draw list.
    const uint32_t queue = crackdown::PedestrianDrawQueue(), indices = crackdown::PedestrianActive();
    uint32_t first = slots - proxies, count = used;
    const auto stack = uint32_t(ctx.r[1]);
    if ((stack & 15) || stack < 0x4000) return;
    for (auto off : {0x1000u, 0x2000u, 0x3000u, 0x4000u})
        if (!Backed(stack - off, 4096)) return;
    PPCContext call = ctx;
    call.r[1] -= 32; // 823308B8 saves the actor at caller SP + 20.
    for (uint32_t i = first; i < slots; ++i) {
        const auto actor = kernel::R32(queue + i * 4);
        const auto selected = BestSkin(actor);
        if (!selected || base[actor + ImageValue(662, 345)] != 1 ||
            (kernel::R16(actor + ImageValue(636, 320)) & 12) != 12)
            continue;
        const auto index = kernel::R16(actor + ImageValue(654, 338));
        if (index >= active || kernel::R32(indices + index * 4) != actor) continue;
        const auto skin = count < kAnimations ? Skins() + count * kSkinBytes : ExtraSkin(actor);
        if (!skin) continue;
        // Free a slot before the native append, even if every entry is in use.
        if (first != i)
            std::memmove(base + queue + (first + 1) * 4, base + queue + first * 4, (i - first) * 4);
        ++first;
        if (count < kAnimations) {
            ppc_st32(base + Owners() + count * 4, actor);
            ppc_st32(base + Count(), count + 1);
        }
        ++count;
        const auto record = actor + ImageValue(528, 244);
        ppc_st32(base + record + 16, selected);
        ppc_st32(base + actor + ImageValue(224, 180), 0);
        ppc_st32(base + record + 60, skin);
        ppc_st32(base + record + 36, skin);
        call.r[3] = actor;
        call.lr = ImageValue(0x8233044C, 0x82365548);
        __imp__sub_82330888(call, base);
    }
    if (count == used) return;
    ppc_st32(base + draw - 8, first - 1);
    ppc_st32(base + draw - 4, slots - first);
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown pedestrian billboard upgrades=%u remaining=%u skinned_queue=%u",
             count - used, slots - first, front + count - used);
}

bool RetainDistantPedestrian(PPCContext& ctx, uint8_t* base) {
    if (crackdown::ViewDistanceLevel() != 2 || !base || uint32_t(ctx.r[31]) != Pool() ||
        !VerifiedCrowd()) return false;

    // Stay inside the grid's native 580 + 50*sqrt(2) outer margin. Match
    // fmuls rounding so a zoomed view cannot bypass the proxy queue. Max
    // LOD can upgrade this proxy only after all near actors have their slots.
    // TU6 compares the bits of positive squared distances in integer registers.
    auto asFloat = [&](int reg) { return std::bit_cast<float>(uint32_t(ctx.r[reg])); };
    const double squared = crackdown::tu6 ? asFloat(6) : ctx.f[13];
    const double outer = crackdown::tu6 ? asFloat(17) : ctx.f[29];
    const double proxy = crackdown::tu6 ? asFloat(16) : ctx.f[31];
    const float scaled = float(squared * ctx.f[ImageValue(26, 31)]);
    if (outer != 580.0 * 580.0 || proxy != 195.0 * 195.0 || !(squared > outer && squared <= 650.0 * 650.0) ||
        !std::isfinite(scaled) || scaled <= proxy) return false;

    const uint32_t actor = uint32_t(ctx.r[30]), first = crackdown::PedestrianActors();
    const uint32_t slots = crackdown::PedestrianCapacity(), reserve = slots / 10;
    const uint32_t indices = crackdown::PedestrianActive();
    const uint32_t slot = actor - first;
    if (slot >= slots * Stride() || slot % Stride() || !Backed(actor, Stride())) return false;
    const uint32_t active = kernel::R32(Pool() + 9024);
    const uint32_t index = kernel::R16(actor + ImageValue(654, 338));
    const auto draw = Pool() + DrawOffset();
    const uint32_t front = kernel::R32(draw - 12);
    const uint32_t tail = kernel::R32(draw - 8);
    const uint32_t queued = kernel::R32(draw - 4);
    // Reserve one tenth of the actor slots for closer arrivals. Without
    // private palettes, also leave 50 animation slots free.
    if (active > slots - reserve || index >= active || kernel::R32(Pool() + 9028) != slots - active ||
        kernel::R32(Pool() + 9032) != active || kernel::R32(FocusCount()) != 1 ||
        tail < reserve || tail >= slots || front > tail - reserve ||
        queued != slots - 1 - tail || front + queued > index ||
        uint32_t(ctx.r[28]) != indices + index * 4 || kernel::R32(indices + index * 4) != actor ||
        kernel::R16(actor + ImageValue(658, 342)) != slot / Stride()) return false;
    if (kernel::R32(Count()) >= 150 && (crackdown::DistantLodLevel() != 2 || !ExtraSkin(actor))) return false;

    // A detached cell clears membership. Never prolong the route into its next
    // path lookup. The route tick decrements +176 on disc and +156 on TU6.
    const auto flags = actor + ImageValue(636, 320), record = actor + ImageValue(528, 244);
    if (kernel::R16(flags) != 1 || kernel::R16(flags + 2) != 1 ||
        base[actor + ImageValue(662, 345)] != 1 || kernel::R16(actor + ImageValue(656, 340)) == 0xFFFF ||
        int32_t(kernel::R32(actor + ImageValue(176, 156))) <= 0 || kernel::R32(record + 4) != actor ||
        !Backed(kernel::R32(record + 8), 52) || !GridHasReserve()) return false;
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown distant pedestrian retained distance_sq=%.9g active=%u native_radius=580 limit=650",
             squared, active);
    return true;
}
