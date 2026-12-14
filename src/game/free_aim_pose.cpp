#include "../common/title_update.h"
#include "free_aim.h"
#include "cpu/ppc_context.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"
#include "core/log.h"

using crackdown::ImageValue;

#include <atomic>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__sub_8230C110);

namespace free_aim_pose {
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
bool Eligible(const uint8_t* base, uint32_t state) {
    if (!base || (state & 3) || !Readable(state, 0x30) || Word(base, state) != ImageValue(0x8208C800, 0x8208EA70)) return false;
    const uint32_t owner = Word(base, state + 0x10);
    if ((owner & 3) || !Readable(owner, ImageValue(0x108, 0x100))) return false;
    const uint32_t character = Word(base, owner + ImageValue(0x104, 0xFC));
    if ((character & 3) || !Readable(character, ImageValue(0x1424, 0xC78))) return false;
    const uint32_t target = Word(base, character + ImageValue(0x1420, 0xC74));
    // Shared eligibility checks the primary character, current provider/port, input capture,
    // vehicle/special modes and held M/K aim. Check this state's owner too.
    return !(target & 3) && Readable(target, 8) && Word(base, target + 4) == character &&
           free_aim::Target(base, target);
}
}  // namespace free_aim_pose

void StabilizeFreeAimReach(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_pose;
    const auto sp = uint32_t(ctx.r[1]), animation = uint32_t(ctx.r[3]), point = uint32_t(ctx.r[7]);
    if (!base || (sp & 15) || sp < 4096 || sp > UINT32_MAX - 192 || point != sp + 176 ||
        !Readable(point, 16) || (animation & 15) || animation < ImageValue(0x19A0, 0x11D0) ||
        !Readable(animation, ImageValue(350, 318))) return;
    const uint32_t character = animation - ImageValue(0x19A0, 0x11D0);
    if (Word(base, animation + 20) != character || !Readable(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4)) return;
    const auto player = Word(base, ImageValue(0x82DE3F3C, 0x82E7B3DC));
    if ((player & 3) || !Readable(player, ImageValue(0x1640, 0x1E84)) || Word(base, player + 0x124) != character + 32 ||
        !Readable(character, ImageValue(0x1424, 0xC78)) || !free_aim::Target(base, Word(base, character + ImageValue(0x1420, 0xC74)))) return;
    const auto camera = Word(base, player + ImageValue(0x163C, 0x1E80));
    if ((camera & 3) || !Readable(camera, ImageValue(6588, 6620)) || Word(base, camera + ImageValue(0x1640, 0x1650)) != player ||
        Word(base, camera + ImageValue(0x1644, 0x1654)) != character || Word(base, camera + ImageValue(0x196C, 0x198C)) != 4) return;

    // 82284170 constructs the camera eye with both shoulder offsets. At a
    // close surface the camera hit can cross behind the arm pivot. Keep the
    // visual target in front by extending the same ray, with a soft knee.
    const float height = float(ctx.f[1]), x = ppc_ldf32(base + camera + ImageValue(6580, 6612)), y = ppc_ldf32(base + camera + ImageValue(6584, 6616));
    if (!(height > 0 && height < 4 && std::abs(x) < 10 && std::abs(y) < 10)) return;
    // Match 82217A40. The active animation job can supply a replacement
    // transform instead of using the character's current world transform.
    // TU6 moved only the animation override matrix from +0x110 to +0xF0.
    const uint32_t transform = (base[animation + ImageValue(349, 317)] & 0x80) ? animation - ImageValue(0, 32) : character;
    float ray[3], length2 = 0, along = 0, up2 = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const auto p = base + i * 4;
        const float end = ppc_ldf32(p + point);
        const float eye = ppc_ldf32(p + camera + 320) + x * ppc_ldf32(p + camera + 272) +
                          y * ppc_ldf32(p + camera + 288);
        const float up = ppc_ldf32(p + transform + 288);
        const float pivot = ppc_ldf32(p + transform + 320) + height * up;
        up2 += up * up;
        ray[i] = end - eye;
        length2 += ray[i] * ray[i];
        along += (end - pivot) * ray[i];
    }
    if (!(up2 > .98f && up2 < 1.02f && length2 > .0001f && length2 < 144.f)) return;
    const float length = std::sqrt(length2), depth = along / length;
    if (!(depth > -8.f && depth < 3.f)) return;
    // Minimum visual depth 2. Slope grows continuously from zero to one over [1,3].
    const float extra = depth <= 1.f ? 2.f - depth : .25f * (3.f - depth) * (3.f - depth);
    for (unsigned i = 0; i < 3; ++i) {
        auto* p = base + point + i * 4;
        ppc_stf32(p, ppc_ldf32(p) + ray[i] * (extra / length));
    }
}

void RequestFreeAimPose(PPCContext& ctx, uint8_t* base) {
    const uint32_t target = uint32_t(ctx.r[3]);
    if (!base || (target & 3) || !free_aim_pose::Readable(target, 8) ||
        !free_aim::Target(base, target)) return;
    const uint32_t character = free_aim_pose::Word(base, target + 4);
    if (character > UINT32_MAX - ImageValue(0x4C30, 0x4064)) return;
    // The primary character constructor registers this state as an event handler.
    // Its own per-frame update starts only after native ready entry installs it
    // as the owner's current state. Request from targeting input so a lowered state can start.
    const uint32_t state = character + ImageValue(0x4C30, 0x4064);
    if (!free_aim_pose::Eligible(base, state)) return;
    const uint32_t token = free_aim_pose::Word(base, state + 4);
    // Preserve ready/fire/reload animation states and any queued native action/callback.
    if ((token >= ImageValue(0x82E52A96, 0x82EE8C4F) && token <= ImageValue(0x82E52A99, 0x82EE8C52)) || base[state + 0x1A] ||
        base[state + 0x1B] || free_aim_pose::Word(base, state + 0x1C)) return;
    // Ready entry at 8230B254 clears the current upper-body action and
    // queued handlers. Let the native equipment cycle finish before re-entry.
    const uint32_t owner = free_aim_pose::Word(base, state + 0x10);
    const uint32_t cycle = character + ImageValue(0x4C8C, 0x40C0);
    if (cycle > character && free_aim_pose::Readable(cycle, 0x20) &&
        free_aim_pose::Word(base, cycle) == ImageValue(0x8208C930, 0x8208EBA0) &&
        free_aim_pose::Word(base, cycle + 0x10) == owner &&
        (free_aim_pose::Word(base, owner + ImageValue(0xF8, 0xF0)) == cycle ||
         ppc_ld16(base + cycle + 0x1A) || free_aim_pose::Word(base, cycle + 0x1C))) return;
    const uint32_t sp = uint32_t(ctx.r[1]);
    if ((sp & 15) || sp < 0x1000 || !free_aim_pose::Readable(sp - 0x1000, 0x1080)) return;
    PPCContext call = ctx;
    call.r[3] = state;
    call.r[4] = 0;
    // Native action2 requests the ready pose through the guarded state dispatcher.
    // Action3 (fire), trigger input, ammo and recoil stay native. Do not copy callee
    // registers back: the original targeting commit still receives its exact ABI.
    __imp__sub_8230C110(call, base);
    static std::atomic<unsigned> reported{0};
    if (reported.load(std::memory_order_relaxed) < 16 &&
        reported.fetch_add(1, std::memory_order_relaxed) < 16 && free_aim_pose::Readable(state, 0x30))
        LOGR("free-aim pose: target=%08X state=%08X accepted=%u token=%08X->%08X pending=%02X%02X",
             target, state, unsigned(call.r[3] & 0xFF), token,
             free_aim_pose::Word(base, state + 4), base[state + 0x1A], base[state + 0x1B]);
}

void HoldFreeAimPose(PPCContext& ctx, uint8_t* base) {
    if (free_aim_pose::Eligible(base, uint32_t(ctx.r[31]))) ctx.r[3] = 1;
    // Release resumes the original idle timer and normal lowering transition.
}

void PreserveFreeAimReady(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_pose;
    const uint32_t state = uint32_t(ctx.r[31]);
    if (ctx.r[11] != 1 || !Eligible(base, state) || Word(base, state + 4) != ImageValue(0x82E52A96, 0x82EE8C4F) ||
        ppc_ld16(base + state + 0x1A) || Word(base, state + 0x1C)) return;
    const uint32_t owner = Word(base, state + 0x10);
    if (Word(base, owner + ImageValue(0xF8, 0xF0)) != state) return;
    // 8230BF40 tests the same proximity flag as 8230C3D8. Switching
    // to 2A9B here would make the next held input request 2A96 again.
    // Change only this decision. BFC0 still checks explicit lowering.
    ctx.r[11] = 0;
}

void MaintainFreeAimFacing(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_pose;
    const uint32_t player = uint32_t(ctx.r[30]);
    if (!base || ctx.r[29] || !free_aim::Player(base, player) ||
        !Readable(player, ImageValue(0x1640, 0x1E84)) || Word(base, player + ImageValue(0x145C, 0x16B0)) != 2) return;
    const uint32_t component = Word(base, player + 0x124), camera = Word(base, player + ImageValue(0x163C, 0x1E80));
    if (component <= 32 || (component & 3) || (camera & 15) || !Readable(camera, ImageValue(0x1970, 0x1990)) ||
        Word(base, camera + ImageValue(0x1640, 0x1650)) != player || Word(base, camera + ImageValue(0x1644, 0x1654)) != component - 32 ||
        Word(base, camera + ImageValue(0x196C, 0x198C)) != 4) return;
    const uint32_t character = component - 32;
    if (!Readable(character, ImageValue(0x4CAC, 0x40E0))) return;
    const uint32_t owner = character + ImageValue(0x1430, 0xC80), state = Word(base, owner + ImageValue(0xF8, 0xF0));
    const uint8_t phase = base[owner + ImageValue(1183, 1141)];
    // Reload, equipment cycle and the short carry transition before ready.
    if (!((state == character + ImageValue(0x4C60, 0x4094) && phase == 12 && Word(base, state) == ImageValue(0x8208C8A8, 0x8208EB18)) ||
          (state == character + ImageValue(0x4C8C, 0x40C0) && phase == 6 && Word(base, state) == ImageValue(0x8208C930, 0x8208EBA0)) ||
          (state == character + ImageValue(0x4C00, 0x4034) && phase == 3 && Word(base, state) == ImageValue(0x8208C778, 0x8208E9E8)))) return;
    if (Word(base, state + 16) != owner) return;
    // Case 2 takes its horizontal forward vector from the camera. Movement
    // at player+5072 and the independent aiming/animation channels stay native.
    ctx.r[29] = 2;
}

void ProjectFreeAimPose(PPCContext& ctx, uint8_t* base) {
    if (!base || !free_aim::Player(base, uint32_t(ctx.r[30]))) return;
    // Only the ready-animation gate at 824FD9A4 sees held M/K aim. The native
    // function keeps its direct-ray point and facing limits. Its later query
    // at 824FDDD0 still distinguishes a real lock before fetching a lock point.
    const uint32_t native = uint32_t(ctx.r[3]);
    ctx.r[3] = 1;
    static std::atomic<unsigned> reported{0};
    if (reported.load(std::memory_order_relaxed) < 8 &&
        reported.fetch_add(1, std::memory_order_relaxed) < 8)
        LOGR("free-aim visual: player=%08X native=%u held=1", uint32_t(ctx.r[30]), native & 0xFF);
}
