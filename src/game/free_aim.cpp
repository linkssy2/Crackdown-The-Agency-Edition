#include "../common/title_update.h"
#include "free_aim.h"
#include "../common/input.h"
#include "cpu/ppc_context.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"

using crackdown::ImageValue;

#include <bit>
#include <cmath>

namespace free_aim {
bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}
uint32_t Word(const uint8_t* base, uint32_t address) {
    const auto* p = base + address;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint32_t Character(const uint8_t* base, uint32_t player) {
    if (!base || (player & 3) || !Readable(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4) ||
        player != Word(base, ImageValue(0x82DE3F3C, 0x82E7B3DC)) || !Readable(player, ImageValue(0x1640, 0x1E84))) return 0;
    const uint32_t component = Word(base, player + 0x124);
    if (component < 0x20 || (component & 3)) return 0;
    const uint32_t character = component - 0x20;
    if (!Readable(character, ImageValue(0x18C9, 0x1100)) || !(base[character + ImageValue(0x18C8, 0x10FF)] & 2) ||
        (base[character + ImageValue(0x1551, 0xD91)] & 0x10) || (base[character + ImageValue(0x18C0, 0x10F6)] & ImageValue(8, 4))) return 0;
    return character;
}
static bool PlayerInput(const uint8_t* base, uint32_t player, bool pointing) {
    if (!Character(base, player) || !Readable(ImageValue(0x82DE3EA8, 0x82E7B344), 4) || !Readable(ImageValue(0x82DE3F90, 0x82E7B43C), 4) ||
        !Readable(ImageValue(0x82D94DD8, 0x82E27CB4), 4) || Word(base, ImageValue(0x82DE3EA8, 0x82E7B344))) return false;
    const uint32_t replay = Word(base, ImageValue(0x82DE3F90, 0x82E7B43C));
    if (replay == 2 || replay == 4) return false;
    const uint32_t manager = Word(base, ImageValue(0x82D94DD8, 0x82E27CB4));
    if ((manager & 3) || !Readable(manager, 0x20) || !base[manager + 0x1C]) return false;
    const uint32_t provider = Word(base, manager + 0x14), user = Word(base, manager + 0x18);
    return user < 4 && !(provider & 3) && Readable(provider, 4) &&
        Word(base, provider) == ImageValue(0x820AB074, 0x820B1824) &&
        (pointing ? crackdown::KeyboardPointing(int(user)) : crackdown::KeyboardAimActive(int(user)));
}
bool Player(const uint8_t* base, uint32_t player) { return PlayerInput(base, player, false); }
static bool TargetInput(const uint8_t* base, uint32_t target, bool pointing) {
    if (!base || !Readable(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4) || (target & 3) || !Readable(target, 8)) return false;
    const uint32_t player = Word(base, ImageValue(0x82DE3F3C, 0x82E7B3DC)), character = Character(base, player);
    return character && Word(base, character + ImageValue(0x1420, 0xC74)) == target &&
        Word(base, target) == ImageValue(0x820CA8F0, 0x820D2400) && Word(base, target + 4) == character &&
        PlayerInput(base, player, pointing);
}
bool Target(const uint8_t* base, uint32_t target) { return TargetInput(base, target, false); }
uint32_t CameraPlayer(const uint8_t* base, uint32_t camera) {
    if (!base || (camera & 3) || !Readable(camera, ImageValue(0x1970, 0x1990))) return 0;
    const uint32_t player = Word(base, camera + ImageValue(0x1640, 0x1650)), character = Character(base, player);
    return character && Word(base, camera + ImageValue(0x1644, 0x1654)) == character &&
        Word(base, player + ImageValue(0x163C, 0x1E80)) == camera ? player : 0;
}
bool Camera(const uint8_t* base, uint32_t camera) {
    return Player(base, CameraPlayer(base, camera));
}
bool Angle(const uint8_t* base, uint32_t player, uint32_t offset, double& value) {
    const float angle = std::bit_cast<float>(Word(base, player + offset));
    if (!std::isfinite(angle)) return false;
    value = angle;
    return true;
}
struct View { uint32_t camera = 0, player = 0, clock = 0, frame = 0; };
thread_local View view;
bool Frame(const uint8_t* base, uint32_t& clock, uint32_t& frame) {
    if (!base || !Readable(ImageValue(0x82DE25C0, 0x82E79A14), 4)) return false;
    clock = Word(base, ImageValue(0x82DE25C0, 0x82E79A14));
    if ((clock & 3) || !Readable(clock, 0x14)) return false;
    frame = Word(base, clock + 0x10);
    return true;
}
bool ExitView(PPCContext& ctx, const uint8_t* base) {
    const uint32_t camera = uint32_t(ctx.r[31]), next = uint32_t(ctx.r[26]);
    uint32_t clock = 0, frame = 0;
    return view.camera && view.player && (next == 0 || next == 1) && view.camera == camera &&
        CameraPlayer(base, camera) == view.player && Word(base, camera + ImageValue(0x196C, 0x198C)) == 4 &&
        Frame(base, clock, frame) && clock == view.clock && uint32_t(frame - view.frame) <= 1;
}
}  // namespace free_aim

void MouseVehicleSelection(PPCContext& ctx, uint8_t* base) {
    // 824D1CC0 moves some vehicles to collision layer 6. The stock
    // camera selection mask sees their layer-4 bodies but misses layer 6.
    // Keep the same finite ray, self exclusion and closest-hit ordering.
    const auto sp = uint32_t(ctx.r[1]), target = uint32_t(ctx.r[30]);
    if (!base || uint32_t(ctx.r[5]) != 0x2178DB17 || (sp & 15) ||
        !free_aim::Readable(sp, 0x120) || free_aim::Word(base, sp + 0x118) != ImageValue(0x825776B8, 0x825E2070) ||
        !free_aim::Readable(target, ImageValue(0x2E0, 0x2F0)) || free_aim::Word(base, target + ImageValue(0x2DC, 0x2EC))) return;
    if (free_aim::Target(base, target) || free_aim::TargetInput(base, target, true))
        ctx.r[5] |= 1u << 6;
}

bool DirectMouseSelection(PPCContext& ctx, uint8_t* base) {
    const uint32_t target = uint32_t(ctx.r[29]);
    // Leave a real controller lock and the zoomed part-selection path alone.
    return free_aim::TargetInput(base, target, true) && free_aim::Readable(target, ImageValue(0x2E0, 0x2F0)) &&
           !free_aim::Word(base, target + ImageValue(0x2DC, 0x2EC));
}

PPC_EXTERN_FUNC(__imp__sub_82578660);
PPC_FUNC(sub_82578660) {
    const bool free = free_aim::Target(base, uint32_t(ctx.r[3]));
    if (free) ctx.r[4] = 0;
    // Keep the original intrusive-reference release, unlock notification and return state.
    __imp__sub_82578660(ctx, base);
}

void FreeAimCameraModern(PPCContext& ctx, uint8_t* base) {
    if ((ctx.r[30] == 2 || ctx.r[30] == 3) && free_aim::Player(base, uint32_t(ctx.r[ImageValue(28, 27)]))) ctx.r[30] = 0;
}
void FreeAimCameraClassic(PPCContext& ctx, uint8_t* base) {
    if ((ctx.r[30] == 2 || ctx.r[30] == 3) && free_aim::Player(base, uint32_t(ctx.r[27]))) ctx.r[30] = 0;
}
void RequestFreeAimView(PPCContext& ctx, uint8_t* base) {
    const uint32_t camera = uint32_t(ctx.r[31]);
    if (!free_aim::Camera(base, camera)) return;
    uint32_t clock = 0, frame = 0;
    if (!free_aim::Frame(base, clock, frame)) return;
    free_aim::view = {camera, free_aim::CameraPlayer(base, camera), clock, frame};
    // Only the three state-selection operands change. The actual target-follow flag stays native.
    ctx.r[11] = 1;
}
void FreeAimViewTarget(PPCContext& ctx, uint8_t* base) {
    if (free_aim::Camera(base, uint32_t(ctx.r[31]))) ctx.r[3] = 0;
}
void FreeAimViewYaw(PPCContext& ctx, uint8_t* base) {
    const uint32_t camera = uint32_t(ctx.r[31]);
    if (free_aim::Camera(base, camera)) free_aim::Angle(base, free_aim::CameraPlayer(base, camera), ImageValue(0x1494, 0x16FC), ctx.f[1]);
}
void FreeAimViewPitch(PPCContext& ctx, uint8_t* base) {
    const uint32_t camera = uint32_t(ctx.r[31]);
    if (free_aim::Camera(base, camera)) free_aim::Angle(base, free_aim::CameraPlayer(base, camera), ImageValue(0x1490, 0x16F8), ctx.f[13]);
}
void FreeAimExitPitch(PPCContext& ctx, uint8_t* base) {
    if (free_aim::ExitView(ctx, base)) free_aim::Angle(base, free_aim::view.player, ImageValue(0x1490, 0x16F8), ctx.f[0]);
}
void FreeAimExitYaw(PPCContext& ctx, uint8_t* base) {
    if (free_aim::ExitView(ctx, base)) free_aim::Angle(base, free_aim::view.player, ImageValue(0x1494, 0x16FC), ctx.f[1]);
}
void FinishFreeAimViewTransition(PPCContext& ctx, uint8_t*) {
    if (free_aim::view.camera == uint32_t(ctx.r[31]) && uint32_t(ctx.r[26]) != 4) free_aim::view = {};
}
