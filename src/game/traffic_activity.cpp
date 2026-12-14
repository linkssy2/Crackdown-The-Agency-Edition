#include "population_traffic.h"
#include "kernel/kernel.h"

using crackdown::ImageValue;

namespace crackdown::traffic {
bool VerifiedTrafficActivity() {
    static const bool verified = [] {
        const auto& image = kernel::LoadedImage();
        if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
            image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
        constexpr crackdown::traffic::TrafficSite checks[] = {
            {0x82074D7C, 0x82130298, 0x820751B0, 0x82140298},
            {0x82130298, 0xC1A30060, 0x82140298, 0xC1A30060},
            {0x821302B8, 0xEDAD037A, 0x821402B8, 0xEDAD037A},
            {0x821302BC, 0xC00B6D54, 0x821402BC, 0xC00BDA70},
            {0x821302C4, 0xFF0D0000, 0x821402C4, 0xFF0D0000},
            {0x821302D0, 0x5563063E, 0x821402D0, 0x5563063E},
            {0x821315B4, 0x817D000C, 0x82141984, 0x817F000C},
            {0x821315CC, 0x83FD001C, 0x8214199C, 0x83DF001C},
            {0x821315F8, 0x817E0010, 0x821419C8, 0x817D0010},
            {0x82131604, 0x4E800421, 0x821419D4, 0x4E800421},
            {0x82131608, 0x546B063E, 0x821419D8, 0x546B063E},
            {0x82131610, 0x419A0020, 0x821419E0, 0x419A0020},
            {0x8213162C, 0x48000F0D, 0x821419FC, 0x48001805},
            {0x82131898, 0x817C000C, 0x82141D8C, 0x817F000C},
            {0x821318B0, 0x83DC001C, 0x82141DA4, 0x83DF001C},
            {0x821318DC, 0x817D0010, 0x82141DD0, 0x817D0010},
            {0x821318E8, 0x4E800421, 0x82141DDC, 0x4E800421},
            {0x821318EC, 0x546B063E, 0x82141DE0, 0x546B063E},
            {0x821318F4, 0x419A0024, 0x82141DE8, 0x419A0024},
            {0x82131910, 0x48000C29, 0x82141E04, 0x480013FD},
            {0x82131920, 0x3B39FFFF, 0x82141F1C, 0x3B39FFFF},
            {0x82135720, 0x835E2338, 0x821464E8, 0x835E9778},
            {0x82135750, 0x81080018, 0x82146518, 0x81080018},
            {0x82135770, 0xFF800890, 0x82146538, 0xFF800890},
            {0x82135778, 0x816B0020, 0x82146540, 0x816B0020},
            {0x82135788, 0xFF600890, 0x82146550, 0xFF600890},
            {0x821357AC, 0x83790000, 0x82146574, 0x83790000},
            {0x821357E8, 0x816B00F8, 0x821465B0, 0x816B00F8},
            {0x821357F0, 0xEFE0683A, 0x821465B8, 0xEFE0683A},
            {0x821357F8, 0x4E800421, 0x821465C0, 0x4E800421},
            {0x82135804, 0x419A0124, 0x821465CC, 0x419A0124},
            {0x82135808, 0xFF1FD800, 0x821465D0, 0xFF1FD800},
            {0x8213580C, 0x409900F8, 0x821465D4, 0x409900F8},
            {0x8213581C, 0x482646FD, 0x821465E4, 0x48294065},
            {0x82135904, 0x817B0098, 0x821466CC, 0x817B0098},
            {0x82135928, 0xFF1FE000, 0x821466F0, 0xFF1FE000},
            {0x8213592C, 0x40980054, 0x821466F4, 0x40980054},
            {0x82135930, 0x38A00001, 0x821466F8, 0x38A00001},
            {0x8213593C, 0x482645DD, 0x82146704, 0x48293F45},
            {0x82135968, 0x48004039, 0x82146730, 0x48476909},
            {0x82135978, 0x4BFFC1D1, 0x82146740, 0x4BFFBA09},
            {0x82135A08, 0x4BFFC331, 0x821467D0, 0x4BFFBB69},
            {0x820B6390, 0x82399FA0, 0x820BD888, 0x823DA6D0},
            {0x82399FA8, 0x812300F4, 0x823DA6D8, 0x812300F4},
            {0x82399F98, 0x996300F8, 0x823DA6C8, 0x996300F8},
            {0x8251104C, 0x817F00E0, 0x82577DCC, 0x817F00E0},
            {0x82511058, 0x817F00B0, 0x82577DD8, 0x817F00B0},
            {0x82511090, 0x897F00F8, 0x82577E30, 0x897F00F8},
            {0x82511C44, 0x9181FFF8, 0x82578C04, 0x9181FFF8},
            {0x82511C50, 0x9421FF80, 0x82578C10, 0x9421FF80},
            {0x82511C54, 0x3D60830A, 0x82578C14, 0x3D60830D},
            {0x82511C5C, 0x396B5B68, 0x82578C1C, 0x396BCBD0},
            {0x82511C64, 0x814B0058, 0x82578C24, 0x814B0058},
            {0x82511C68, 0x1D4A03C8, 0x82578C28, 0x1D4A03C8},
            {0x82511C74, 0x894903C4, 0x82578C34, 0x894903C4},
            {0x82511C84, 0x890B001D, 0x82578C44, 0x890B001D},
            {0x82511CA8, 0x894A0120, 0x82578C68, 0x894A0120},
            {0x82511CAC, 0x7DA95C2E, 0x82578C6C, 0x7DA95C2E},
            {0x8206F3D4, 0x3B808081, 0x8206F434, 0x3B808081},
            {0x82511CCC, 0xEC0C0032, 0x82578C8C, 0xEC0C0032},
            {0x82511CD0, 0xEC000372, 0x82578C90, 0xEC000372},
            {0x82511CD4, 0xEC000072, 0x82578C94, 0xEC000072},
            {0x82511CD8, 0xEC2002F2, 0x82578C98, 0xEC2002F2},
            {0x82511CDC, 0x485A41ED, 0x82578C9C, 0x485C6C4D},
            {0x82511CF8, 0x7D6A5851, 0x82578CB8, 0x7D6A5851},
            {0x82511D18, 0x7FCBF378, 0x82578CD8, 0x7FCBF378},
            {0x82512140, 0x214A0020, 0x82579114, 0x214A0020},
            {0x825121A0, 0x4BE81151, 0x82579174, 0x4BE5A6CD},
            {0x825121B0, 0x4BE81141, 0x82579184, 0x4BE5A6BD},
            {0x825122FC, 0x4BFFF945, 0x825792D0, 0x4BFFF931},
            {0x826A4FB8, 0xC00B07F0, 0x8272CD40, 0xC00B07F0},
            {0x826A4FDC, 0xC00B0804, 0x8272CD64, 0xC00B0804},
            {0x82511F00, 0x8AD20090, 0x82578EA0, 0x8AB20090},
            {0x82511FB4, 0x566B482C, 0x82578F54, 0x566B482C},
            {0x82511FBC, 0x396B01FC, 0x82578F5C, 0x3BAB01FC},
            {0x82511FCC, 0x814B000C, 0x82578F6C, 0x817D000C},
            {0x82511FD8, 0x394AFFE0, 0x82578F78, 0x3BEBFFE0},
            {0x82511FE4, 0x814A04AC, 0x82578FB0, 0x817F04B0},
            {0x8251249C, 0x38C00002, 0x8257946C, 0x38C00002},
            {0x825124D4, 0x38C00003, 0x825794A4, 0x38C00003},
            {0x82512AF4, 0x39000001, 0x82579A34, 0x39000001},
            {0x82512524, 0x480005FD, 0x825794F4, 0x4800056D},
            {0x82512B60, 0x39440020, 0x82579AA0, 0x39440020},
            {0x82512BD8, 0x914B000C, 0x82579B18, 0x914B000C},
            {0x825163DC, 0x93FB04AC, 0x8257D314, 0x93FB04B0},
            {0x824C20D0, 0x394A6298, 0x82515258, 0x394AD790},
            {0x824C20EC, 0x915F0000, 0x82515274, 0x915F0000},
            {0x824C2110, 0x390868A8, 0x82515298, 0x3908DDD4},
            {0x824C2130, 0x911F0020, 0x825152B8, 0x911F0020},
            {0x824D0220, 0x912A0690, 0x8252E1A0, 0x912A0690},
            {0x824D1700, 0x815F0C40, 0x8252FC48, 0x815F0C30},
            {0x824D1704, 0x816A00BC, 0x8252FC4C, 0x816A00BC},
            {0x824D1710, 0x396BFFE0, 0x8252FC58, 0x396BFFE0},
            {0x82135AE4, 0x81630124, 0x821468AC, 0x81630124},
            {0x82135AF8, 0x896B1551, 0x821468C0, 0x896B0D91},
            {0x82135AFC, 0x556B06F6, 0x821468C4, 0x556B06F6},
            {0x82135B1C, 0x806B15CC, 0x821468E4, 0x806B0E04},
            {0x8229FBEC, 0x916A0690, 0x822C8A94, 0x916A0690},
            {0x8207BC18, 0x8213FE00, 0x8207C4F0, 0x821503F0},
            {0x8213FE00, 0x81630124, 0x821503F0, 0x81630124},
            {0x8213FE08, 0x386BFFE0, 0x821503F8, 0x386BFFE0},
            {0x8213FE18, 0x816B00F8, 0x82150408, 0x816B00F8},
            {0x822E36C8, 0x816300BC, 0x82314894, 0x816300BC},
            {0x822E36E0, 0x816B141C, 0x823148AC, 0x814A0C70},
            {0x822E36F4, 0x7F0A5840, 0x823148B0, 0x7F0B5040},
            {0x822E5A20, 0x892B012E, 0x82316D68, 0x892B011D},
            {0x822E5A24, 0x396A0C30, 0x82316D6C, 0x396A0C20},
            {0x822E5A40, 0x39690310, 0x82316D88, 0x3969030C},
        };
        for (const auto& check : checks) {
            const auto pc = ImageValue(check.pc, check.updatePc);
            if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(check.word, check.updateWord)) return false;
        }
        return true;
    }();
    return verified;
}

namespace {
bool Readable(uint32_t at, uint32_t bytes) {
    if (!at || (at & 3) || at > UINT32_MAX - bytes) return false;
    for (uint64_t p = at & ~(mem::kPage - 1); p < uint64_t(at) + bytes; p += mem::kPage)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

bool ModelClass(uint32_t actor, uint32_t type) {
    const uint32_t model = kernel::R32(actor + 368);
    return Readable(model, 1684) && kernel::R32(model + 1680) == type;
}

bool WatchedInVolume(uint32_t actor, uint32_t volume, uint32_t traffic, uint8_t* base) {
    if (!Readable(actor, ImageValue(1200, 1204)) ||
        kernel::R32(actor) != ImageValue(0x820B6298, 0x820BD790) || kernel::R32(actor + 32) != ImageValue(0x820B68A8, 0x820BDDD4) ||
        !kernel::R32(actor + 224) || kernel::R32(actor + 176) || base[actor + 248] > 1 ||
        !ModelClass(actor, 2)) return false;

    // 825163DC tags population cars 1..3. Require the spawning bank's live
    // reference too, since cars can change owners or outlive their spawn.
    const uint32_t kind = kernel::R32(actor + ImageValue(1196, 1200));
    if (kind < 1 || kind > 3) return false;
    const uint32_t player = kernel::R32(ImageValue(0x82DE3F3C, 0x82E7B3DC));
    if (!Readable(player, 0x128)) return false;
    const uint32_t component = kernel::R32(player + 0x124);
    if (component <= 32 || !Readable(component - 32, ImageValue(0x15D0, 0xE08)) ||
        kernel::R32(component - 32 + ImageValue(0x15CC, 0xE04)) == actor) return false;

    const uint32_t bank = base[volume + 144];
    if (bank >= 2) return false;
    const uint32_t watchers = traffic + 508 + bank * 512;
    for (unsigned i = 0; i < 32; ++i) {
        const uint32_t observer = watchers + i * 16;
        if (kernel::R32(observer + 12) == actor + 32)
            return kernel::R32(observer) == ImageValue(0x8207B734, 0x8207519C);
    }
    return false;
}

bool TrafficMember(uint32_t manager, uint32_t actor, uint32_t volume, uint8_t* base, bool active) {
    const uint32_t traffic = ExtendedTrafficManager(volume, base);
    if (!traffic || manager != kernel::R32(ImageValue(0x82DE2338, 0x82E79778)) ||
        !Readable(actor, 372) || base[actor + 248] != unsigned(active) ||
        kernel::R32(actor + 244) != unsigned(active) ||
        !Readable(kernel::R32(actor + 152), 70)) return false;
    if (kernel::R32(actor) == ImageValue(0x820B6298, 0x820BD790)) return WatchedInVolume(actor, volume, traffic, base);

    // 822E36C8 compares the seat's AI reference with the character's.
    // 8213FE00 resolves that AI back to the character for membership.
    if (!ModelClass(actor, 3) || !Readable(actor, ImageValue(0x15D0, 0xE08)) ||
        !(base[actor + ImageValue(5457, 3473)] & 0x10) || base[actor + ImageValue(5470, 3485)] != 0) return false;
    // TU6 823148AC stores the controller itself. Its seat still points to +32.
    const uint32_t ai = kernel::R32(actor + ImageValue(5148, 3184));
    const uint32_t controller = ai + ImageValue(0, 32);
    if (controller <= 32 || !Readable(controller - 32, 296) ||
        kernel::R32(controller - 32) != ImageValue(0x8207BB20, 0x8207C3F8) ||
        kernel::R32(controller - 32 + 292) != actor + 32) return false;
    const uint32_t car = kernel::R32(actor + ImageValue(0x15CC, 0xE04));
    if (!WatchedInVolume(car, volume, traffic, base) || !Readable(car, ImageValue(3140, 3124))) return false;
    const uint32_t end = kernel::R32(car + ImageValue(3120, 3104));
    if ((end & 3) || end < car + ImageValue(3140, 3124)) return false;
    const uint32_t seat = kernel::R32(car + ImageValue(3136, 3120));
    return Readable(seat, 192) && kernel::R32(seat + 188) == controller;
}

bool ExtendMember(const PPCContext& ctx, uint8_t* base, bool active) {
    if (!TrafficMember(uint32_t(ctx.r[26]), uint32_t(ctx.r[27]), uint32_t(ctx.r[28]), base, active)) return false;
    const bool car = kernel::R32(uint32_t(ctx.r[27])) == ImageValue(0x820B6298, 0x820BD790);
    static std::atomic_flag reported[2][2]{};
    auto& flag = reported[car][active];
    if (!flag.test(std::memory_order_relaxed) && !flag.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown Max traffic %s %s distance_sq=%.9g", car ? "car" : "driver",
             active ? "retained" : "admitted", double(ctx.f[31]));
    return true;
}
}

bool WatchedCar(uint32_t actor, uint32_t volume, uint8_t* base) {
    const uint32_t traffic = ExtendedTrafficManager(volume, base);
    return traffic && WatchedInVolume(actor, volume, traffic, base);
}
}

bool RetainWatchedTraffic(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    constexpr float outer = activityRadius + 5.f;
    return ctx.f[27] == 105.f * 105.f && ctx.f[31] > ctx.f[27] && ctx.f[31] <= outer * outer &&
           ExtendMember(ctx, base, true);
}

bool AdmitWatchedTraffic(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    return ctx.f[28] == 100.f * 100.f && ctx.f[31] >= ctx.f[28] && ctx.f[31] < activityRadius * activityRadius &&
           ExtendMember(ctx, base, false);
}

void CheckQueuedTrafficDistance(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    // 82130298 returns the volume test in r3 and leaves the squared XZ
    // distance in f13. A discarded event is never retried while still a member.
    constexpr float outer = activityRadius + 5.f;
    if (!base || ctx.r[3] || ctx.f[0] != 105.f * 105.f ||
        !(ctx.f[13] > ctx.f[0] && ctx.f[13] <= outer * outer)) return;
    const bool budgeted = uint32_t(ctx.lr) == ImageValue(0x821318EC, 0x82141DE0);
    if (!budgeted && uint32_t(ctx.lr) != ImageValue(0x82131608, 0x821419D8)) return;
    // TU6 shares the register layout across the two drains.
    const uint32_t manager = uint32_t(ctx.r[budgeted && !crackdown::tu6 ? 31 : 28]);
    const uint32_t entry = uint32_t(ctx.r[crackdown::tu6 ? 31 : (budgeted ? 28 : 29)]);
    const uint32_t volume = uint32_t(ctx.r[budgeted || crackdown::tu6 ? 30 : 31]);
    if (uint32_t(ctx.r[budgeted || crackdown::tu6 ? 29 : 30]) != ImageValue(0x82074D6C, 0x820751A0) ||
        !Readable(entry, 32) || kernel::R32(entry + 28) != volume) return;
    const uint32_t ref = kernel::R32(entry + 12);
    if (ref <= 32 || !TrafficMember(manager, ref - 32, volume, base, true)) return;
    ctx.r[3] = 1;
    const bool car = kernel::R32(ref - 32) == ImageValue(0x820B6298, 0x820BD790);
    static std::atomic_flag reported[2]{};
    if (!reported[car].test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown Max traffic %s activation queued distance_sq=%.9g", car ? "car" : "driver", ctx.f[13]);
}

void ScaleOrdinaryTrafficDemand(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    const uint32_t settings = ImageValue(0x830A5B68, 0x830CCBD0), caller = ImageValue(0x82512300, 0x825792D4);
    const uint32_t sp = uint32_t(ctx.r[1]), bank = uint32_t(ctx.r[4]), region = uint32_t(ctx.r[5]);
    if (!base || uint32_t(ctx.lr) != caller || (sp & 15) || !Readable(sp, 128) ||
        kernel::R32(sp) != sp + 128 || kernel::R32(sp + 120) != caller ||
        !Readable(ImageValue(0x82DE2338, 0x82E79778), 4) || !Readable(settings, 100)) return;
    const uint32_t volume = kernel::R32(ImageValue(0x82DE2338, 0x82E79778)) + 288;
    const uint32_t traffic = ExtendedTrafficManager(volume, base);
    if (!traffic || uint32_t(ctx.r[3]) != traffic || bank != base[volume + 144] ||
        !Readable(region, 2056) || !kernel::R32(region + 84)) return;

    // Check the same district bounds as 826A4E70 and the last cumulative
    // weight in its current day/night table. Zero and scripted limits stay native.
    const float x = ppc_ldf32(base + volume + 96), z = ppc_ldf32(base + volume + 104);
    const uint32_t mode = kernel::R32(settings + 88);
    if (!(ppc_ldf32(base + region + 2032) < x && x < ppc_ldf32(base + region + 2048) &&
          ppc_ldf32(base + region + 2036) < z && z < ppc_ldf32(base + region + 2052)) ||
        mode > 1 || base[settings + 29] != 30 || ctx.f[11] != 30. ||
        ppc_ldf32(base + settings + 44) != 1.f || ctx.f[13] != 1. ||
        !(ctx.f[1] > 0 && ctx.f[1] <= 1.) || !ctx.r[30] || ctx.r[30] > 30 ||
        ctx.r[31] > 30 - ctx.r[30]) return;
    const uint32_t table = region + 96 + mode * 968, count = base[table + 964];
    if (!count || count > 16) return;
    const uint32_t weight = base[table + 288 + 40 * count];
    if (!weight || weight == 255 || ctx.r[10] != weight || ctx.f[0] != weight * (1.f / 255.f)) return;

    // Only ordinary demand changes. The guest still applies the road scale,
    // subtracts current cars and limits additions by both free actor pools.
    const float scaled = float(ctx.f[0]) * 1.5f;
    ctx.f[0] = scaled < 1.f ? scaled : 1.f;
    // Two visible approaches can overlap. Offer one spare pair at a time
    // for an uncovered road, at most two cars above the district target.
    const float scale = float(ctx.f[1]);
    const float capacity = scale * 30.f;
    const uint32_t present = uint32_t(ctx.r[31]);
    const uint32_t target = uint32_t(float(ctx.f[0]) * scale * 30.f);
    if (target && present >= target && present - target < 2 &&
        capacity >= present + 1 && ApproachingRoad(traffic, base)) {
        const float weightForOne = (present + 1.5f) / capacity;
        ctx.f[0] = weightForOne < 1.f ? weightForOne : 1.f;
        static std::atomic_flag requested[2]{};
        auto& flag = requested[present - target];
        if (!flag.test(std::memory_order_relaxed) && !flag.test_and_set(std::memory_order_relaxed))
            LOGR("Crackdown Max incoming traffic request target=%u present=%u remaining=%u",
                 target, present, uint32_t(ctx.r[30]));
    }
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown Max ordinary traffic weight=%u scaled=%.5g remaining=%u",
             weight, ctx.f[0], uint32_t(ctx.r[30]));
}
