#include "../common/graphics_quality.h"
#include "population_traffic.h"
#include "kernel/kernel.h"
#include <bit>

using crackdown::ImageValue;

namespace {
bool BaseDiscTrafficDraw() {
    static const bool verified = [] {
        const auto& image = kernel::LoadedImage();
        if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
            image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
        constexpr crackdown::traffic::TrafficSite checks[] = {
            {0x82331EB4, 0x48000425, 0x823671DC, 0x48000425},
            {0x82331EDC, 0x480003FD, 0x82367204, 0x480003FD},
            {0x8233237C, 0x7C7EF92E, 0x823676A4, 0x7C7EF92E},
            {0x82332804, 0x39590002, 0x82367A78, 0x395A0002},
            {0x823330EC, 0x917F0104, 0x823683AC, 0x917F005C},
            {0x8233ABE0, 0xC3FF0060, 0x8236FE14, 0xC3FF0058},
            {0x8233ABE4, 0x813F0064, 0x8236FE18, 0x813F005C},
            {0x8233AC08, 0x7FA7F82E, 0x8236FE40, 0x7FA7F82E},
            {0x8233AC4C, 0x39690002, 0x8236FE84, 0x39690012},
            {0x8233AC6C, 0x7CABF82E, 0x8236FEA4, 0x7CABF82E},
            {0x8233AD28, 0x817D0008, 0x8236FF60, 0x817D0008},
            {0x8233AD34, 0x817D000C, 0x8236FF6C, 0x817D000C},
            {0x8233AD58, 0x80EB0004, 0x8236FF90, 0x80EB0004},
            {0x8233AD5C, 0x4837F29D, 0x8236FF94, 0x483D33FD},
            {0x82332A28, 0x387F0FC0, 0x82367CC8, 0x387F0FC0},
            {0x82332AAC, 0x396003E8, 0x82367D4C, 0x396003E8},
            {0x82332AC0, 0x386301E0, 0x82367D60, 0x386301B0},
            {0x82332F44, 0xC00BA140, 0x82368204, 0xC00BA944},
            {0x82332F8C, 0x83210050, 0x8236824C, 0x83210050},
            {0x82332FCC, 0x4800056D, 0x8236828C, 0x48000575},
            {0x82333000, 0x7F0AC800, 0x823682C0, 0x7F0AC800},
            {0x82333008, 0x616B0030, 0x823682C8, 0x616B0030},
            {0x82333014, 0x48000605, 0x823682D4, 0x4800060D},
            {0x82333030, 0x394000C0, 0x823682F0, 0x394000C0},
            {0x823335E4, 0x9164007C, 0x823688AC, 0x91640190},
            {0x82333644, 0x9BE30070, 0x8236890C, 0x9BE301AB},
            {0x82335788, 0xC00AA140, 0x8236A9AC, 0xC00AA944},
            {0x823357E0, 0x907F0008, 0x8236AA04, 0x907F0008},
            {0x82332C80, 0x98E30112, 0x82367F20, 0x98E30182},
            {0x82332FF4, 0xB17F0110, 0x823682B4, 0xB17F0180},
            {0x823336C0, 0x556B07FE, 0x82368988, 0x556B07FE},
            {0x8233338C, 0xB15F0110, 0x8236864C, 0xB15F0180},
            {0x82333448, 0x997F0070, 0x82368708, 0x997F01AB},
            {0x823330DC, 0xB15F0110, 0x8236839C, 0xB15F0180},
            {0x824D0204, 0x815F0170, 0x8252E184, 0x815F0170},
            {0x824D0208, 0x39200002, 0x8252E188, 0x39200002},
            {0x824D0220, 0x912A0690, 0x8252E1A0, 0x912A0690},
            {0x82395754, 0x395F0140, 0x823D5DD4, 0x395F0140},
            {0x82395758, 0x38690120, 0x823D5DD8, 0x38690120},
            {0x82395774, 0x4BDA0B05, 0x823D5DF4, 0x4BD71265},
            {0x82395778, 0x48000008, 0x823D5DF8, 0x48000008},
            {0x82395784, 0xFF010000, 0x823D5E04, 0xFF010000},
            {0x8239579C, 0x817F0170, 0x823D5E1C, 0x817F0170},
            {0x823957D4, 0x910A0324, 0x823D5E54, 0x910A0324},
            {0x823957D8, 0x992A0333, 0x823D5E58, 0x992A0333},
            {0x82136284, 0x89630148, 0x82147064, 0x89630148},
            {0x8213628C, 0xC00AAC08, 0x8214706C, 0xC00AB438},
            {0x821362C4, 0x39430060, 0x821470A4, 0x39430060},
            {0x821362D8, 0x394A00A0, 0x821470B8, 0x394A00A0},
            {0x82332DB8, 0xC00BA138, 0x82368068, 0xC00BA93C},
            {0x82332F34, 0x394B0060, 0x823681F4, 0x394B0060},
            {0x8233315C, 0xFF0D6000, 0x8236841C, 0xFF0D6000},
            {0x82333170, 0x480004A9, 0x82368430, 0x480004B1},
            {0x82332DD8, 0x7DA9452E, 0x82368088, 0x7DA9452E},
            {0x82332DE4, 0xEDAD002A, 0x82368094, 0xEDAD002A},
            {0x82332DE8, 0xEC000032, 0x82368098, 0xEC000032},
            {0x82332E58, 0x7C095D2E, 0x82368108, 0x7C095D2E},
            {0x82332E60, 0xEC0D0372, 0x82368110, 0xEC0D0372},
            {0x82332E68, 0x7C095D2E, 0x82368118, 0x7C095D2E},
        };
        for (const auto& check : checks) {
            const auto pc = ImageValue(check.pc, check.updatePc);
            if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(check.word, check.updateWord)) return false;
        }
        return true;
    }();
    return verified;
}

bool Present(uint32_t address, uint64_t bytes) {
    if (!address || !bytes || bytes > (uint64_t(1) << 32) - address) return false;
    const uint64_t end = uint64_t(address) + bytes;
    for (uint64_t p = address & ~(mem::kPage - 1); p < end; p += mem::kPage)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

bool Header(uint32_t address, uint32_t bytes) {
    return !(address & 3) && Present(address, bytes);
}

bool TrafficRoadCode() {
    static const bool verified = [] {
        const auto& image = kernel::LoadedImage();
        constexpr crackdown::traffic::TrafficSite checks[] = {
            {0x82074D80, 0x821302D8, 0x820751B4, 0x821402D8},
            {0x82074D84, 0x821302E8, 0x820751B8, 0x821402E8},
            {0x82074D8C, 0x82130308, 0x820751C0, 0x82140308},
            {0x82074D90, 0x82135E60, 0x820751C4, 0x82146C40},
            {0x82074D94, 0x82136118, 0x820751C8, 0x82146EF8},
            {0x821302DC, 0xC02BAC08, 0x821402DC, 0xC02BB438},
            {0x821302E0, 0x4E800020, 0x821402E0, 0x4E800020},
            {0x821302EC, 0xC02B6D4C, 0x821402EC, 0xC02BDA68},
            {0x82503554, 0x7FCBF92E, 0x82566DEC, 0x7FCBF92E},
            {0x825035D8, 0x914B000C, 0x82566E70, 0x914B000C},
            {0x825106D8, 0x93EB3F50, 0x82577440, 0x93EBB3F4},
            {0x82510820, 0x907F0104, 0x825775A0, 0x907F0104},
            {0x8251147C, 0x3BDF0058, 0x8257839C, 0x3BDF0058},
            {0x825114A0, 0x3BBF0084, 0x825783C0, 0x3BBF0084},
            {0x825114D8, 0x915D0000, 0x825783F8, 0x915D0000},
            {0x825119F4, 0x387C0084, 0x8257897C, 0x387C0084},
            {0x82511A28, 0x389C0058, 0x825789B0, 0x389C0058},
            {0x82514AB4, 0x807F0000, 0x8257B9EC, 0x807F0000},
            {0x82514ADC, 0x816B0018, 0x8257BA14, 0x816B0018},
            {0x82514AE4, 0x4E800421, 0x8257BA1C, 0x4E800421},
            {0x82514AE8, 0x38810050, 0x8257BA20, 0x38810050},
            {0x82514AF4, 0x4BC22395, 0x8257BA2C, 0x4BBCC195},
            {0x82514B50, 0x2B0B0020, 0x8257BA88, 0x2B0B0020},
            {0x825125A8, 0x48002E19, 0x82579578, 0x48002D81},
            {0x82515858, 0x81490024, 0x8257C790, 0x81490024},
            {0x825158A4, 0x4E800421, 0x8257C7DC, 0x4E800421},
            {0x82515C1C, 0x81490024, 0x8257CB54, 0x81490024},
            {0x82515C5C, 0x4E800421, 0x8257CB94, 0x4E800421},
            {0x82516010, 0x816B0028, 0x8257CF48, 0x816B0028},
            {0x82516018, 0x4E800421, 0x8257CF50, 0x4E800421},
            {0x82135E64, 0x489880A9, 0x82146C44, 0x48A008E9},
            {0x82135E70, 0x9421FEB0, 0x82146C50, 0x9421FEB0},
            {0x82135FCC, 0x4E800421, 0x82146DAC, 0x4E800421},
            {0x82135FEC, 0xEF81E828, 0x82146DCC, 0xEF81E828},
            {0x82135FFC, 0x4E800421, 0x82146DDC, 0x4E800421},
            {0x82136000, 0xEC01E828, 0x82146DE0, 0xEC01E828},
            {0x82136010, 0xEC00DF3C, 0x82146DF0, 0xEC00DF3C},
            {0x8213611C, 0x48987E01, 0x82146EFC, 0x48A00641},
            {0x82136120, 0x9421FF80, 0x82146F00, 0x9421FF80},
            {0x82136154, 0x4E800421, 0x82146F34, 0x4E800421},
            {0x82136170, 0xEC210028, 0x82146F50, 0xEC210028},
            {0x82136174, 0x4803B92D, 0x82146F54, 0x4803C3BD},
            {0x8251258C, 0x4800246D, 0x8257955C, 0x480023D5},
            {0x82514A40, 0x7D293850, 0x8257B978, 0x7D293850},
            {0x82514A48, 0x5529103A, 0x8257B980, 0x5529103A},
            {0x82514A50, 0x7C69582E, 0x8257B988, 0x7C69582E},
            {0x82514A54, 0x914B0080, 0x8257B98C, 0x914B0080},
            {0x82514A5C, 0x7D49592E, 0x8257B994, 0x7D49592E},
            {0x82514B80, 0x816B0034, 0x8257BAB8, 0x816B0034},
            {0x82514B84, 0x548A1838, 0x8257BABC, 0x548A1838},
            {0x825153E4, 0x816B0034, 0x8257C31C, 0x816B0034},
            {0x825153E8, 0x548A1838, 0x8257C320, 0x548A1838},
            {0x82344104, 0x917F0090, 0x8237979C, 0x917F019C},
            {0x823335A8, 0x39240030, 0x82368870, 0x39240080},
            {0x823335CC, 0x7C0049CE, 0x82368894, 0x7C0049CE},
            {0x8233319C, 0xD01F0100, 0x8236845C, 0xD01F0058},
            {0x823331AC, 0x48000045, 0x8236846C, 0x48000045},
        };
        for (const auto& check : checks) {
            const auto pc = ImageValue(check.pc, check.updatePc);
            if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(check.word, check.updateWord)) return false;
        }
        return true;
    }();
    return verified;
}

// Native far-car meshes use 28-byte vertices and unsigned 16-bit indices.
// Each holder contains an XDK handle and its element count.
bool MeshStream(uint32_t holder, uint32_t stride) {
    if (!Header(holder, 8)) return false;
    const uint32_t handle = kernel::R32(holder), count = kernel::R32(holder + 4);
    if (!count || !Header(handle, 32)) return false;
    const uint32_t data = kernel::R32(handle + 24), size = kernel::R32(handle + 28);
    const uint64_t needed = uint64_t(count) * stride;
    if (stride == 2)
        return !(kernel::R32(handle) >> 31) && needed <= size && Present(data, needed);
    return needed <= (size & 0x03FFFFFCu) && Present(data & ~3u, needed);
}

bool HasLod4(uint32_t draw) {
    if (!Header(draw, 12)) return false;
    const uint32_t mesh = kernel::R32(draw), material = kernel::R32(draw + 8);
    if (!Header(mesh, 16) || !Header(material, 52)) return false;
    // This binding reads the six-word fetch starting at material+28. Its first
    // texture page and any separate mip chain must already have backing memory.
    const uint32_t base = kernel::R32(material + 32) & 0xFFFFF000u;
    const uint32_t mips = kernel::R32(material + 48) & 0xFFFFF000u;
    if ((kernel::R32(material + 28) & 3) != 2 || !Present(base, 1) || (mips && !Present(mips, 1))) return false;
    return MeshStream(kernel::R32(mesh + 8), 28) && MeshStream(kernel::R32(mesh + 12), 2);
}
}

namespace crackdown::traffic {
static uint32_t TrafficManager() {
    if (!Header(ImageValue(0x82DE3F50, 0x82E7B3F4), 4)) return 0;
    const auto population = kernel::R32(ImageValue(0x82DE3F50, 0x82E7B3F4));
    if (!Header(population, 264) || kernel::R32(population) != ImageValue(0x820BCD80, 0x820C42F8)) return 0;
    const auto manager = kernel::R32(population + 260);
    return Header(manager, 1536) && kernel::R32(manager) == ImageValue(0x820BCF48, 0x820C44C0) &&
        kernel::R32(manager + 88) == ImageValue(0x820BCEFC, 0x820C4478) && kernel::R32(manager + 132) == ImageValue(0x820BCF40, 0x820C44B8) ? manager : 0;
}

uint32_t ExtendedTrafficManager(uint32_t volume, uint8_t* base) {
    if (!base || DistantCarsLevel() != 2 || ViewDistanceLevel() != 2 || !BaseDiscTrafficDraw() ||
        !TrafficRoadCode() || !VerifiedTrafficActivity() || !Header(ImageValue(0x82DE2338, 0x82E79778), 4) ||
        !Header(ImageValue(0x82DE6D4C, 0x82E7DA68), 12) || !Header(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4) || !Header(ImageValue(0x82BAAC08, 0x82C3B438), 8)) return 0;
    const auto manager = kernel::R32(ImageValue(0x82DE2338, 0x82E79778)), player = kernel::R32(ImageValue(0x82DE3F3C, 0x82E7B3DC));
    // One normal local activity volume. Special cameras and split screen
    // keep every native threshold, including the two road queries.
    const bool normal = Header(manager, 617) && base[manager + 616] == 1 && kernel::R32(manager + 608) == volume &&
        volume == manager + 288 && kernel::R32(volume) == ImageValue(0x82074D6C, 0x820751A0) &&
        kernel::R32(volume + 20) == 0 && base[volume + 144] < 2 &&
        Header(player, ImageValue(5392, 5284)) && kernel::R32(player + ImageValue(5388, 5280)) == volume &&
        ppc_ldf32(base + ImageValue(0x82BAAC08, 0x82C3B438)) == 100.f && ppc_ldf32(base + ImageValue(0x82BAAC0C, 0x82C3B43C)) == 5.f &&
        ppc_ldf32(base + ImageValue(0x82DE6D4C, 0x82E7DA68)) == 10000.f && ppc_ldf32(base + ImageValue(0x82DE6D50, 0x82E7DA6C)) == 105.f &&
        ppc_ldf32(base + ImageValue(0x82DE6D54, 0x82E7DA70)) == 11025.f;
    return normal ? TrafficManager() : 0;
}
}

void TrafficRoadSearch(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    if (ctx.f[1] != 10000. || !base || !Header(uint32_t(ctx.r[31]), 4)) return;
    const auto traffic = ExtendedTrafficManager(kernel::R32(uint32_t(ctx.r[31])), base);
    if (traffic && uint32_t(ctx.r[28]) == traffic + 88 && uint32_t(ctx.r[29]) == traffic + 132)
        ctx.f[1] = activityRadius * activityRadius;
}

void TrafficRoadRadius(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    // The line solver reads the radius twice. Match both calls and the
    // curve solver to their traffic callers via the original saved LR.
    const auto lr = uint32_t(ctx.lr), sp = uint32_t(ctx.r[1]);
    const bool line = lr == ImageValue(0x82135FD0, 0x82146DB0) || lr == ImageValue(0x82136000, 0x82146DE0);
    const uint32_t frame = line ? 336 : 128;
    if ((!line && lr != ImageValue(0x82136158, 0x82146F38)) || ctx.f[1] != 100. || !base || (sp & 15) || !Header(sp, frame)) return;
    const auto caller = kernel::R32(sp + frame - 8);
    if (line ? (caller != ImageValue(0x825158A8, 0x8257C7E0) && caller != ImageValue(0x82515C60, 0x8257CB98)) : caller != ImageValue(0x8251601C, 0x8257CF54)) return;
    if (!ExtendedTrafficManager(uint32_t(ctx.r[3]), base)) return;
    ctx.f[1] = activityRadius;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown Max traffic road radius=%.0f caller=%08X", double(activityRadius), caller);
}

// Only give an approaching proxy priority if no existing traffic car is
// within one fade width. Count newly allocated cars before activation too.
static bool UncoveredApproach(uint32_t traffic, uint32_t car, uint8_t* base) {
    const uint32_t volume = kernel::R32(ImageValue(0x82DE2338, 0x82E79778)) + 288;
    const uint32_t bank = base[volume + 144];
    if (bank >= 2) return false;
    const uint32_t watchers = traffic + 508 + bank * 512;
    constexpr float width = crackdown::traffic::trafficFadeEnd - crackdown::traffic::trafficFadeStart;
    for (unsigned i = 0; i < 32; ++i) {
        const uint32_t watcher = watchers + i * 16, ref = kernel::R32(watcher + 12);
        if (!ref) continue;
        if (ref <= 32 || kernel::R32(watcher) != ImageValue(0x8207B734, 0x8207519C) || !Header(ref - 32, 332) ||
            kernel::R32(ref - 32) != ImageValue(0x820B6298, 0x820BD790) || kernel::R32(ref) != ImageValue(0x820B68A8, 0x820BDDD4)) return false;
        const uint32_t position = ref - 32 + 320;
        const float x = ppc_ldf32(base + car + ImageValue(64, 144)) - ppc_ldf32(base + position);
        const float y = ppc_ldf32(base + car + ImageValue(68, 148)) - ppc_ldf32(base + position + 4);
        const float z = ppc_ldf32(base + car + ImageValue(72, 152)) - ppc_ldf32(base + position + 8);
        if (!(x*x + y*y + z*z > width*width)) return false;
    }
    return true;
}

// Both callers have verified the local traffic manager. The demand check
// only needs a match. The subsequent pick must check the live list again.
bool crackdown::traffic::ApproachingRoad(uint32_t traffic, uint8_t* base, uint32_t* offset) {
    const uint32_t pool = Pool(), stride = Stride();
    const uint32_t list = traffic + 136, count = kernel::R32(list + 128);
    if (!count || count > 32 || !Header(NativeQueue() - 36, 36)) return false;
    const uint32_t faded = kernel::R32(NativeQueue() - 4);
    if (!faded || !Header(pool + 16, 8) || !Header(ImageValue(0x830A5B68, 0x830CCBD0), 4) || !Header(ImageValue(0x82D7B630, 0x82E0E910), 4)) return false;
    constexpr float inner = trafficFadeStart, outer = trafficFadeEnd, crossing = activityRadius - 5.f;
    const uint32_t capacity = Capacity(), active = kernel::R32(pool + 20);
    if (kernel::R32(pool + 16) != capacity || active > capacity || faded > active ||
        kernel::R32(NativeQueue() - 8) > active - faded ||
        ppc_ldf32(base + NativeQueue() - 16) != inner * inner ||
        ppc_ldf32(base + NativeQueue() - 12) != outer * outer) return false;
    const uint32_t graph = kernel::R32(ImageValue(0x830A5B68, 0x830CCBD0));
    if (!Header(graph, 56) || kernel::R32(ImageValue(0x82D7B630, 0x82E0E910)) != graph) return false;
    const uint32_t edges = kernel::R32(graph + 52), total = kernel::R32(graph + 40);
    if (!edges || (edges & 3) || !total || total > (UINT32_MAX - edges) / 8) return false;

    const uint32_t centre = NativeQueue() - 36;
    const float cx = ppc_ldf32(base + centre), cz = ppc_ldf32(base + centre + 8);
    float nearest = outer * outer, best = outer * outer;
    // Inspect only the fading tail of the last draw queue, with the same
    // upper bound as the road list. Pool slots may have since been recycled.
    for (unsigned i = 0; i < faded && i < 32; ++i) {
        const uint32_t slot = Queue() + (capacity - 1 - i) * 4;
        if (!Header(slot, 4)) return false;
        const uint32_t car = kernel::R32(slot), relative = car - Actors();
        if (relative >= capacity * stride || relative % stride || !Header(car, stride) ||
            base[car + ImageValue(112, 427)] != 1 || kernel::R32(car + ImageValue(276, 388)) != car ||
            (kernel::R16(car + ImageValue(272, 384)) & 0x3C) != 0x0C || int32_t(kernel::R32(car + ImageValue(124, 400))) <= 0) continue;
        const uint32_t index = kernel::R16(car + ImageValue(130, 422)), entry = Table() + index * 4;
        if (index >= active || !Header(entry, 4) || kernel::R32(entry) != car) continue;
        const float dx = ppc_ldf32(base + car + ImageValue(64, 144)) - cx, dz = ppc_ldf32(base + car + ImageValue(72, 152)) - cz;
        const float d2 = dx * dx + dz * dz;
        const float approach = dx * ppc_ldf32(base + car + ImageValue(48, 128)) + dz * ppc_ldf32(base + car + ImageValue(56, 136));
        if (!(d2 > inner * inner && d2 < outer * outer && approach < 0.f)) continue;
        // Prefer a car about to reach the crossing over one just past it.
        const float rank = d2 >= crossing * crossing ? d2 - crossing * crossing : outer * outer - d2;
        if (rank >= best) continue;
        const uint32_t edge = kernel::R32(car + ImageValue(144, 412)), id = (edge - edges) / 8;
        if (!id || id >= total || edge != edges + 8 * id || !Header(edge, 8) ||
            kernel::R32(edge) != id || kernel::R32(edge + 4) != graph) continue;
        for (unsigned j = 0; j < count; ++j) {
            if (kernel::R32(list + j * 4) != id) continue;
            if (!UncoveredApproach(traffic, car, base)) break;
            if (!offset) return true;
            *offset = j * 4;
            nearest = d2;
            best = rank;
            break;
        }
    }
    if (nearest == outer * outer) return false;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown Max traffic matching approach distance_sq=%.9g roads=%u", double(nearest), count);
    return true;
}

// 825149F8 has advanced its RNG. Replace only the index for its native swap.
void PreferApproachingTrafficRoad(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    if (!base || uint32_t(ctx.lr) != ImageValue(0x82512590, 0x82579560) || ctx.r[10] < 1 || ctx.r[10] >= 32 ||
        !Header(ImageValue(0x82DE2338, 0x82E79778), 4)) return;
    const uint32_t traffic = ExtendedTrafficManager(kernel::R32(ImageValue(0x82DE2338, 0x82E79778)) + 288, base);
    const uint32_t list = uint32_t(ctx.r[11]), count = uint32_t(ctx.r[10]) + 1;
    if (!traffic || list != traffic + 136 || kernel::R32(list + 128) != count ||
        (ctx.r[9] & 3) || ctx.r[9] >= 4 * count) return;
    uint32_t choice;
    if (ApproachingRoad(traffic, base, &choice)) ctx.r[9] = choice;
}

void ChooseDistantTrafficLod(PPCContext& ctx, uint8_t* base) {
    if (uint32_t(ctx.r[9]) != 1 || crackdown::DistantCarsLevel() != 2 || !base || !BaseDiscTrafficDraw()) return;
    if (!HasLod4(uint32_t(ctx.r[31]) + ImageValue(0, 64))) return;
    ctx.r[9] = 0; // both native bindings consume r9; the actor's stored selector and fade stay native
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown distant traffic LOD level=2 native=5 selected=4 mesh_and_material=resident");
}

// 82395774 queries the activity volume for model opacity. Only extend this
// return for existing cVehicle models (824D0220 sets class 2). The actor's own
// scripted opacity still caps f1 at 82395784. Leave all simulation calls alone.
void ExtendVehicleDrawRadius(PPCContext& ctx, uint8_t* base) {
    const double native = ctx.f[1];
    if (!(native >= 0 && native < 1) || crackdown::ViewDistanceLevel() != 2 ||
        !base || !BaseDiscTrafficDraw()) return;
    const uint32_t actor = uint32_t(ctx.r[31]);
    if (!Header(actor, 380) || !(ppc_ldf32(base+actor+376) > native)) return;
    const uint32_t model = kernel::R32(actor+368);
    if (!Header(model, 1684) || kernel::R32(model+1680) != 2) return;

    constexpr float handoff = 200.f;
    if (!Header(ImageValue(0x82DE2338, 0x82E79778), 4) || !Header(ImageValue(0x82F5D260, 0x82F8DC40), 4) ||
        ppc_ldf32(base+ImageValue(0x82BAAC08, 0x82C3B438)) != 100.f || ppc_ldf32(base+ImageValue(0x82BAA138, 0x82C3A93C)) != handoff ||
        ppc_ldf32(base+ImageValue(0x82BA9054, 0x82C3972C)) != 1.f) return;
    const uint32_t manager = kernel::R32(ImageValue(0x82DE2338, 0x82E79778)), camera = kernel::R32(ImageValue(0x82F5D260, 0x82F8DC40));
    if (!Header(manager, 617) || base[manager+288+328] != 1 || !Header(camera, 108)) return;

    // Existing interactive cars can move out of the activity volume. Keep
    // their own scripted opacity and bound the extension relative to both centres.
    const auto distanceSq = [&](uint32_t center) {
        const float x = ppc_ldf32(base+actor+320) - ppc_ldf32(base+center);
        const float z = ppc_ldf32(base+actor+328) - ppc_ldf32(base+center+8);
        return x*x + z*z;
    };
    const float activity = distanceSq(manager+288+96), crowd = distanceSq(camera+96);
    if (!(activity < handoff*handoff && crowd < handoff*handoff)) return;
    // Fade tracked traffic before the original removal path takes it out
    // of the extended volume. Other existing vehicles keep their draw range.
    const bool watched = crackdown::traffic::WatchedCar(actor, manager + 288, base);
    const float end = watched ? crackdown::traffic::trafficFadeEnd : handoff;
    const float fadeStart = watched ? crackdown::traffic::trafficFadeStart : handoff - 10.f;
    const float limit = end*end, start = fadeStart*fadeStart;
    if (!(activity < limit && crowd < limit)) return;
    const float d2 = activity > crowd ? activity : crowd;
    const float alpha = d2 <= start ? 1.f : (limit-d2)/(limit-start);
    if (alpha <= native) return;
    ctx.f[1] = alpha;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown vehicle draw radius native=100 limit=%.0f distance_sq=%.9g activity_alpha=%.5g selected_alpha=%.5g",
             double(end), double(d2), native, double(alpha));
}

void TrafficApproachBand(PPCContext& ctx, uint8_t* base) {
    if (crackdown::ViewDistanceLevel() != 2 || !base || uint32_t(ctx.r[9]) != crackdown::traffic::Pool() ||
        ctx.f[0] != 200. || ctx.f[13] != 20. || !BaseDiscTrafficDraw() ||
        !Header(ImageValue(0x82F5D260, 0x82F8DC40), 12) || kernel::R32(ImageValue(0x82F5D268, 0x82F8DC48)) != 1 ||
        !Header(kernel::R32(ImageValue(0x82F5D260, 0x82F8DC40)), 108) || ppc_ldf32(base + ImageValue(0x82BAAC08, 0x82C3B438)) != 100.f) return;
    // Mirror the watched car's squared-distance fade over the same range.
    if (Header(ImageValue(0x82DE2338, 0x82E79778), 4) &&
        crackdown::traffic::ExtendedTrafficManager(kernel::R32(ImageValue(0x82DE2338, 0x82E79778)) + 288, base)) {
        ctx.f[0] = crackdown::traffic::trafficFadeStart;
        return;
    }
    // View distance alone retains the previous visual band.
    ctx.f[0] = 100.;
    ctx.f[13] = 60.;
}

// Only prolong an already active far proxy inside the native traffic grid's
// outer cell margin (3000 + 100*sqrt(2)). Never prolong a pending route lookup.
bool RetainDistantTraffic(PPCContext& ctx, uint8_t* base) {
    using namespace crackdown::traffic;
    const uint32_t pool = Pool(), stride = Stride();
    if (crackdown::ViewDistanceLevel() != 2 || !base || uint32_t(ctx.r[30]) != pool ||
        uint32_t(ctx.r[25]) != std::bit_cast<uint32_t>(3000.f*3000.f) || !BaseDiscTrafficDraw()) return false;
    const auto squared = std::bit_cast<float>(uint32_t(ctx.r[10]));
    if (!(squared > 3000.f*3000.f && squared <= 3140.f*3140.f)) return false;
    const uint32_t capacity = Capacity(), reserve = capacity / 10;
    const uint32_t car = uint32_t(ctx.r[31]), offset = car - Actors();
    if (offset >= capacity * stride || offset % stride || !Header(car, stride)) return false;
    const uint32_t active = kernel::R32(pool+20), index = kernel::R16(car + ImageValue(130, 422));
    // The active table and both draw queues have the same fixed capacity.
    // Leave room for closer arrivals and require both queues to fit the prefix
    // already visited by this update, even when retirement swaps slots.
    const uint32_t opaque = kernel::R32(NativeQueue() - 8), faded = kernel::R32(NativeQueue() - 4);
    if (kernel::R32(pool+16) != capacity || active > capacity-reserve || index >= active ||
        opaque > index || faded > index-opaque ||
        kernel::R32(pool+24) != capacity-active || kernel::R32(pool+28) != active ||
        uint32_t(ctx.r[28]) != Table()+index*4 || kernel::R32(Table()+index*4) != car ||
        base[car + ImageValue(112, 427)] != 1 || int32_t(kernel::R32(car + ImageValue(124, 400))) <= 0 || kernel::R32(car + ImageValue(276, 388)) != car ||
        base[car + ImageValue(274, 386)] != 1) return false;
    // 8233338C initializes ordinary route proxies to zero. Bit 0 requests
    // a spatial unlink on retirement, not an active test. The native mask
    // already cleared the previous frame's 0x0C visibility bits.
    if (kernel::R16(car + ImageValue(272, 384)) > 1) return false;
    const uint32_t grid = kernel::R32(ImageValue(0x82D7C628, 0x82E0F908));
    if (!Header(grid,1668) || kernel::R32(grid+1568) != capacity ||
        ppc_ldf32(base+grid+1576) != 3000.f || ppc_ldf32(base+grid+1584) != 100.f) return false;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown far traffic retained distance_sq=%.9g active=%u native_radius=3000 limit=3140",
             double(squared), active);
    return true;
}
