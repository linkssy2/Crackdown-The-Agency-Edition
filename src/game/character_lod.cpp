#include "../common/graphics_quality.h"
#include "population_people.h"

#include <cmath>

PPC_EXTERN_FUNC(__imp__sub_82218840);

namespace {
using crackdown::ImageValue;

bool VerifiedCharacters() {
    static const bool verified = [] {
        constexpr crackdown::people::Site disc[] = {
            {0x8229FB8C, 0x907F0170}, {0x8229FBD8, 0x39600003}, {0x8229FBEC, 0x916A0690},
            {0x823B9F9C, 0x81640694}, {0x823BA214, 0x896B0000}, {0x823BA3F4, 0x83240694},
            {0x823BA40C, 0x88D90002}, {0x823BA428, 0x40990060}, {0x823BA484, 0x7CEB3B78},
            {0x823BA488, 0x394B003B}, {0x823BA54C, 0x8139013C}, {0x823BA550, 0x396B0047},
            {0x823BAAE8, 0x83250694}, {0x823BAB60, 0x4800005C}, {0x823BABB8, 0x7CFA3B78},
            {0x823BABBC, 0x397A003B}, {0x823BAC50, 0x8119013C}, {0x823B9638, 0x397A003B},
            {0x823B9658, 0x814B0008}, {0x823B965C, 0x816B000C}, {0x823B9698, 0x397A0047},
            {0x822A0A7C, 0x3BDF18E0}, {0x822A0AAC, 0x889F234B}, {0x822A0ACC, 0x4803DE4D},
            {0x822DE98C, 0x387F00C0}, {0x822DE99C, 0x4BF38B7D}, {0x822156E4, 0x909E0014},
            {0x82217544, 0x2B040005}, {0x822175CC, 0x48005F5D}, {0x822175D8, 0x48006141},
            {0x8221D5E4, 0x39200001}, {0x8221D6D4, 0x39400000}, {0x8221D6DC, 0x39200001},
            {0x8221D6FC, 0x4BFFA06D}, {0x8221D700, 0x7FE3FB78}, {0x8221D704, 0x48004FDD},
            {0x8221D8C4, 0x39400001}, {0x8221D8CC, 0x39200001}, {0x8221D500, 0x4BFFA269},
            {0x8221D510, 0x4BFFB331}, {0x8221D518, 0x480051C9}, {0x82218854, 0x9421FE40},
            {0x8221888C, 0x2B1B0000}, {0x822188B8, 0x817F00F0}, {0x822188C4, 0x48123975},
            {0x82222FBC, 0x897F00AC}, {0x82223158, 0x409A0080}, {0x82223174, 0x409A0064},
            {0x82215BD8, 0x812A0168}, {0x82215BE4, 0x810A0164}, {0x82215C1C, 0x814A01EC},
            {0x82215C20, 0x1D6B0DC0}, {0x82215C28, 0x917F0008}, {0x82215EA4, 0x396B01F0},
            {0x82215EEC, 0x917F03B0}, {0x82215EF0, 0x915F00F0}, {0x82218870, 0x815D0FC0},
            {0x82218884, 0x7D4AE82E}, {0x82218888, 0x7F6A5A14}, {0x82218894, 0x817D0108},
            {0x82218898, 0x815D0100}, {0x8233C250, 0x81630018}, {0x8233C26C, 0x91430014},
            {0x8233C934, 0x81030020}, {0x8233C94C, 0x8143000C}, {0x8233C944, 0x83C8000C},
        };
        constexpr crackdown::people::Site update[] = {
            {0x82238D34, 0x909E0014}, {0x82239228, 0x812A0168}, {0x82239234, 0x810A0164},
            {0x8223926C, 0x814A01EC}, {0x82239270, 0x1D6B0DC0}, {0x82239278, 0x917F0008},
            {0x822394F4, 0x396B01F0}, {0x8223953C, 0x917F0390}, {0x82239540, 0x915F00D0},
            {0x822395FC, 0x817F0690}, {0x82239650, 0x387F0090}, {0x8223966C, 0xA17F0138},
            {0x82239748, 0x8BBF03FC}, {0x82239768, 0x815F0350}, {0x8223AB94, 0x2B040005},
            {0x8223AC1C, 0x48005F7D}, {0x8223AC28, 0x48006161}, {0x8223BEA4, 0x9421FE40},
            {0x8223BEC0, 0x815D0FC0}, {0x8223BED4, 0x7D4AE82E}, {0x8223BED8, 0x7F6A5A14},
            {0x8223BEDC, 0x2B1B0000}, {0x8223BEE4, 0x817D0108}, {0x8223BEE8, 0x815D0100},
            {0x8223BEFC, 0xA17F0138}, {0x8223BF08, 0x817F00D0}, {0x8223BF14, 0x4813555D},
            {0x82240B70, 0x4BFFA249}, {0x82240B80, 0x4BFFB311}, {0x82240B88, 0x480054E1},
            {0x82240C54, 0x39200001}, {0x82240D24, 0x397F0350}, {0x82240D44, 0x39400000},
            {0x82240D4C, 0x39200001}, {0x82240D60, 0x48005BB9}, {0x82240D6C, 0x4BFFA04D},
            {0x82240D70, 0x7FE3FB78}, {0x82240D74, 0x480052F5}, {0x82240F34, 0x39400001},
            {0x82240F3C, 0x39200001}, {0x82246944, 0x897F00AC}, {0x82246AE0, 0x409A0080},
            {0x82246AFC, 0x409A0064}, {0x822C8A34, 0x907F0170}, {0x822C8A80, 0x39600003},
            {0x822C8A94, 0x916A0690}, {0x822C987C, 0x3BDF1110}, {0x822C98AC, 0x889F1B9D},
            {0x822C98D0, 0x48045E41}, {0x8230F784, 0x387F00C0}, {0x8230F794, 0x4BF2B3D5},
            {0x82371488, 0x81630018}, {0x823714A4, 0x91430014}, {0x82371B6C, 0x81030020},
            {0x82371B7C, 0x83C8000C}, {0x82371B84, 0x8143000C}, {0x823F9DB8, 0x397A003B},
            {0x823F9DD8, 0x814B0008}, {0x823F9DDC, 0x816B000C}, {0x823F9E18, 0x397A0047},
            {0x823FA7F4, 0x81640694}, {0x823FAA6C, 0x896B0000}, {0x823FAC4C, 0x83240694},
            {0x823FAC64, 0x88D90002}, {0x823FAC80, 0x40990060}, {0x823FACDC, 0x7CEB3B78},
            {0x823FACE0, 0x394B003B}, {0x823FADA4, 0x8139013C}, {0x823FADA8, 0x396B0047},
            {0x823FB340, 0x83250694}, {0x823FB3B8, 0x4800005C}, {0x823FB410, 0x7CFA3B78},
            {0x823FB414, 0x397A003B}, {0x823FB4A8, 0x8119013C},
        };
        return crackdown::people::Matches(disc, update);
    }();
    return verified;
}

bool Backed(uint32_t at, uint32_t bytes) {
    if (!at || (at & 3) || at > UINT32_MAX - (bytes - 1)) return false;
    for (uint64_t page = at; page < uint64_t(at) + bytes; page = (page & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(page))) return false;
    return true;
}

uint32_t CharacterSkin(uint32_t model) {
    if (!Backed(model, 1772) || kernel::R32(model + 1680) != 3) return 0;
    const auto skin = kernel::R32(model + 1684);
    if (!Backed(skin, 328) || !kernel::R8(skin) || kernel::R8(skin + 2)) return 0;
    const auto rig = kernel::R32(skin + 316);
    return Backed(rig, 4) && kernel::R32(rig) && kernel::R32(skin + 324) ? skin : 0;
}

bool ResidentPart(uint32_t mesh) {
    if (!Backed(mesh, 16)) return false;
    for (auto offset : {8u, 12u}) {
        const auto stream = kernel::R32(mesh + offset);
        if (!Backed(stream, 8) || !kernel::R32(stream + 4) || !Backed(kernel::R32(stream), 32)) return false;
    }
    return true;
}

void ChooseMesh(PPCContext& ctx, uint8_t* base, uint32_t model) {
    const uint32_t tier = uint32_t(ctx.r[7]);
    if (!tier || tier > 4 || crackdown::DistantNpcLevel() != 2 || !base || !VerifiedCharacters()) return;
    const uint32_t skin = CharacterSkin(model);
    if (!skin || skin != uint32_t(ctx.r[25])) return;

    // Both passes use the same rig, stride and material. Keep the two part
    // arrays paired, including when the native selector would skip a hole.
    auto body = [skin](uint32_t i) { return kernel::R32(skin + 236 + 4 * i); };
    auto detail = [skin](uint32_t i) { return kernel::R32(skin + 284 + 4 * i); };
    uint32_t original = tier;
    while (original < 6 && !body(original)) ++original;
    if (original == 6) {
        original = tier;
        while (original && !body(original)) --original;
    }
    for (uint32_t i = 0; i < tier && i < original; ++i) {
        if (!ResidentPart(body(i))) continue;
        const uint32_t extra = detail(i);
        if (extra ? !ResidentPart(extra) : detail(original) != 0) continue;
        ctx.r[7] = i;
        static std::atomic_flag reported{};
        if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
            LOGR("Crackdown full character LOD native=%u selected=%u", original, i);
        return;
    }
}

bool ActiveCharacter(uint32_t anim, uint32_t native) {
    if (anim < ImageValue(0x19A0, 0x11D0) || (anim & 15)) return false;
    const auto owner = anim - ImageValue(0x19A0, 0x11D0);
    const auto tier = ImageValue(0x234B, 0x1B9D);
    // TU6 shortens the animation header by 32 bytes. All five clip
    // records retain their 176-byte stride and the manager is unchanged.
    const auto primary = anim + ImageValue(176, 144), secondary = primary + 4 * 176;
    if (!Backed(owner, tier + 1) || kernel::R32(anim + 20) != owner || kernel::R8(owner + tier) != native ||
        !Backed(kernel::R32(anim + ImageValue(1712, 1680)), 4) || !Backed(kernel::R32(primary), 4) ||
        kernel::R16(primary + 168) == 0xFFFF || !CharacterSkin(kernel::R32(owner + 368))) return false;
    // 82215B90 reserves one 55-matrix palette per active full character.
    const auto manager = kernel::R32(ImageValue(0x82DE23D4, 0x82E7981C)), slot = kernel::R32(anim + 4);
    if (!Backed(manager, 4036) || slot >= kernel::R32(manager + 360)) return false;
    const uint32_t palettes = kernel::R32(manager + 492);
    const uint64_t palette = uint64_t(palettes) + uint64_t(slot) * 3520;
    if (!palettes || palette != kernel::R32(anim + 8) || palette != kernel::R32(primary + 64) ||
        !Backed(uint32_t(palette), 3520)) return false;
    // Independent upper-body clips take the same event path regardless of
    // sampling. A synchronized clip can short-circuit the entire update.
    if (!kernel::R32(secondary)) return true;
    const auto layers = kernel::R32(manager + 372);
    return !kernel::R8(secondary + 172) && Backed(kernel::R32(secondary), 4) &&
           kernel::R32(secondary + 64) == manager + 496 && Backed(layers, 200) &&
           Backed(kernel::R32(layers + 160 + 12), 55 * 16) && kernel::R32(manager + 256) < 55;
}
}

void ChooseCharacterMesh(PPCContext& ctx, uint8_t* base) {
    ChooseMesh(ctx, base, uint32_t(ctx.r[5]));
}

void ChooseCharacterMeshAlternate(PPCContext& ctx, uint8_t* base) {
    ChooseMesh(ctx, base, uint32_t(ctx.r[4]));
}

void ChooseCharacterAnimation(PPCContext& ctx, uint8_t* base) {
    // Tiers 3 and 4 share clip advancement and root-motion flags. Tier 3
    // also samples the secondary pose and blends it with the primary.
    if (uint32_t(ctx.r[4]) == 4 && crackdown::DistantNpcLevel() == 2 && base && VerifiedCharacters() &&
        ActiveCharacter(uint32_t(ctx.r[31]), 4)) ctx.r[4] = 3;
}

void FinishCharacterPose(PPCContext& ctx, uint8_t* base) {
    if (crackdown::DistantNpcLevel() != 2 || !base || !VerifiedCharacters()) return;
    const auto anim = uint32_t(ctx.r[31]), sp = uint32_t(ctx.r[1]);
    const auto offset = ImageValue(0x19A0, 0x11D0), tierOffset = ImageValue(0x234B, 0x1B9D) - offset;
    if (anim < offset || !Backed(anim, tierOffset + 1)) return;
    const auto tier = kernel::R8(anim + tierOffset);
    if ((tier != 3 && tier != 4) || !ActiveCharacter(anim, tier) || !std::isfinite(ctx.f[31]) ||
        sp < 0x4000 || (sp & 15) || !Backed(sp - 0x4000, 0x4000)) return;

    // The two near NPC paths run this pose correction immediately before
    // the final palette conversion. Validate the current frame's job and
    // matrix storage before using it. Never run clip or event dispatch twice.
    const uint32_t manager = kernel::R32(ImageValue(0x82DE23D4, 0x82E7981C));
    if (!Backed(manager, 4036)) return;
    const auto frame = kernel::R32(manager + 4032);
    if (frame > 1) return;
    const uint32_t jobs = kernel::R32(manager + 364 + frame * 4);
    const uint64_t job = uint64_t(jobs) + uint64_t(kernel::R32(anim + 4)) * 40;
    if (!jobs || job > UINT32_MAX || !Backed(uint32_t(job), 40)) return;
    const auto rig = kernel::R32(uint32_t(job) + 24), skeleton = kernel::R32(uint32_t(job) + 32);
    if (!Backed(rig, 16) || !Backed(skeleton, 16)) return;
    const auto joints = kernel::R32(rig);
    if (joints != 55 || kernel::R32(manager + 264) >= joints || kernel::R32(manager + 260) >= joints ||
        kernel::R32(manager + 256) >= joints || !Backed(kernel::R32(rig + 12), joints * 4) ||
        !Backed(kernel::R32(skeleton + 12), joints * 4) || !Backed(kernel::R32(uint32_t(job) + 12), joints * 16))
        return;
    PPCContext call = ctx;
    call.r[3] = anim;
    call.r[4] = 0;
    call.f[1] = ctx.f[31];
    __imp__sub_82218840(call, base);
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown full character pose native=%u joints=%u", unsigned(tier), joints);
}
