#include "../common/title_update.h"
#include "free_aim.h"
#include "cpu/ppc_context.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"
#include "core/log.h"

using crackdown::ImageValue;

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

extern "C" void __imp__sub_8233CCF0(PPCContext& __restrict ctx, uint8_t* base) noexcept(false);

namespace free_aim_stance {
bool Readable(uint32_t at, uint32_t size) {
    if (!at || at > UINT32_MAX - size) return false;
    for (uint64_t page = at; page < uint64_t(at) + size; page = (page & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(page))) return false;
    return true;
}
uint32_t Word(const uint8_t* base, uint32_t at) { return ppc_ld32(base + at); }
bool Animation(const uint8_t* base, uint32_t animation) {
    if (!base || (animation & 15) || animation < ImageValue(0x19A0, 0x11D0) || !Readable(animation, ImageValue(0x6B4, 0x694))) return false;
    const uint32_t character = animation - ImageValue(0x19A0, 0x11D0);
    if (Word(base, animation + 0x14) != character || !Readable(character, ImageValue(0x1424, 0xC78))) return false;
    const uint32_t target = Word(base, character + ImageValue(0x1420, 0xC74));
    return !(target & 3) && Readable(target, 8) && Word(base, target + 4) == character &&
           free_aim::Target(base, target);
}
uint32_t Find(const uint8_t* base, uint32_t tree, uint32_t key, unsigned sentinel_byte) {
    if ((tree & 3) || !Readable(tree, 8)) return 0;
    uint32_t node = Word(base, tree + 4);
    if ((node & 3) || !Readable(node, 0x20)) return 0;
    node = Word(base, node + 4);
    for (unsigned depth = 0; depth < 32; ++depth) {
        if ((node & 3) || !Readable(node, 0x20) || base[node + sentinel_byte]) return 0;
        const uint32_t found = Word(base, node + 0xC);
        if (found == key) return node;
        node = Word(base, node + (int32_t(found) < int32_t(key) ? 8 : 0));
    }
    return 0;
}
uint32_t StaticPose(const uint8_t* base, uint32_t animation, uint32_t clip) {
    uint32_t profile = Word(base, animation + ImageValue(0x6B0, 0x690));
    for (unsigned depth = 0; depth < 4; ++depth) {
        if ((profile & 3) || !Readable(profile, 0x5C)) return 0;
        const uint32_t id = Find(base, profile + 0x34, clip, 0x19);
        if (id) {
            const uint32_t resource = Find(base, profile + 0x4C, Word(base, id + 0x10), 0x1D);
            if (!resource || base[resource + 0x18]) return 0;
            const uint32_t data = Word(base, resource + 0x10);
            // The original 107/207 poses have one frame, 55 bones and no events.
            return !(data & 3) && Readable(data, 0x10) && Word(base, data) == 0x3D088889 &&
                   ppc_ld16(base + data + 6) == 55 ? data : 0;
        }
        profile = Word(base, profile + 0x58);
    }
    return 0;
}
bool HeldPair(const uint8_t* base, uint32_t animation, unsigned fire) {
    return fire <= 9 && StaticPose(base, animation, 0x9FF + fire) && StaticPose(base, animation, 0xA09 + fire);
}
// 8223FE90 and 8223F818 select parallel upper-body carry clips. Walking
// has a second direction per mode. Launch, flight and normal landing do not.
unsigned MovingCarry(unsigned motion) {
    constexpr unsigned walk[] = {2310, 2313, 2316};
    constexpr unsigned jump[] = {2325, 2326, 2327, 2328, 2329, 2330, 2331, 2332, 2334, 2336, 2338, 2339};
    // TU6 selectors at 82263BE8 and 82263558 shift the walk modes and
    // share two airborne clips across additional motion states.
    constexpr unsigned jump_tu6[] = {2325, 2326, 2327, 2328, 2328, 2329, 2330, 2331, 2331, 2332, 2334, 2336, 2338, 2339};
    const unsigned first_walk = ImageValue(18, 19);
    if (motion - first_walk < std::size(walk)) return walk[motion - first_walk];
    if (crackdown::tu6) return motion - 29 < std::size(jump_tu6) ? jump_tu6[motion - 29] : 0;
    if (motion >= 28 && motion <= 39) return jump[motion - 28];
    return 0;
}
// 8221AA38..4C records the outgoing action before the carry selector.
// Swaps hand off at the native event while their clip is still playing.
bool MovingReturn(const uint8_t* base, uint32_t animation, uint8_t from) {
    const uint32_t target = Word(base, animation - ImageValue(0x19A0, 0x11D0) + ImageValue(0x1420, 0xC74));
    return Readable(target, ImageValue(0x2E0, 0x2F0)) && !Word(base, target + ImageValue(0x2DC, 0x2EC)) && Readable(animation, ImageValue(2404, 2372)) &&
           MovingCarry(base[animation + ImageValue(2400, 2368)]) &&
           base[animation + ImageValue(2402, 2370)] == 3 && base[animation + ImageValue(2403, 2371)] == from;
}
thread_local bool sampling = false;
struct Sampling {
    uint8_t* base;
    uint32_t scratch;
    std::array<uint8_t, 0x1000> saved;
    Sampling(uint8_t* memory, uint32_t at) : base(memory), scratch(at) {
        std::memcpy(saved.data(), base + scratch, saved.size());
        sampling = true;
    }
    ~Sampling() {
        std::memcpy(base + scratch, saved.data(), saved.size());
        sampling = false;
    }
};
}  // namespace free_aim_stance

void SelectFreeAimStance(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_stance;
    const uint32_t animation = uint32_t(ctx.r[4]);
    if (!Animation(base, animation)) return;
    const unsigned category = base[animation + ImageValue(0x5C, 0x86)], fire = base[animation + ImageValue(0x5E, 0x88)];
    if (category > 8 || ctx.r[5] != 0x9C5 + category || ctx.r[6] != 0x9CE + category ||
        !HeldPair(base, animation, fire)) return;
    // Substitute only the ready pair. Native firing/reload selectors and actions stay intact.
    ctx.r[5] = 0x9FF + fire;
    ctx.r[6] = 0xA09 + fire;
    static std::atomic<unsigned> reported{0};
    if (reported.load(std::memory_order_relaxed) < 4 && reported.fetch_add(1, std::memory_order_relaxed) < 4)
        LOGR("free-aim stance: animation=%08X ready=%04X held=%04X/%04X", animation,
             0x9C5 + category, unsigned(ctx.r[5]), unsigned(ctx.r[6]));
}

void SelectFreeAimReturn(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_stance;
    // The locomotion selector requests a frozen lowered pose one tick before
    // ready. A second request mid-blend accelerates that detour. Request the
    // same held pose once the outgoing action hands off to locomotion.
    const uint32_t animation = uint32_t(ctx.r[29]), clip = uint32_t(ctx.r[4]), motion = uint32_t(ctx.r[6]);
    const bool idle = clip == 2306 || clip == 2353;
    const unsigned first = MovingCarry(motion);
    if ((!idle && !first) || !Animation(base, animation)) return;
    const uint32_t previous = ppc_ld16(base + animation + ImageValue(0x418, 0x3F8));
    const uint32_t carry = Word(base, animation + ImageValue(60, 44));
    if (Word(base, animation + ImageValue(0x4D4, 0x4B4)) || ppc_ld16(base + animation + ImageValue(0x4C8, 0x4A8)) != 0xFFFF) return;
    const bool reload = previous >= 2601 && previous <= 2620;
    if (idle) {
        if (!reload) return;
        if (motion || (clip == 2353 && carry != 2)) return;
    } else {
        const unsigned start = first + (carry == 2 ? 47 : 0);
        if ((!reload && (previous < 2401 || previous > 2404)) || (carry != 1 && carry != 2) ||
            (clip != start && !(motion <= ImageValue(20, 21) && clip == start + 1)) ||
            !MovingReturn(base, animation, reload ? 12 : 6) ||
            base[animation + ImageValue(2400, 2368)] != motion) return;
    }
    const uint32_t layer = animation + ImageValue(0x370, 0x350), data = Word(base, layer);
    if ((data & 3) || !Readable(data, 4)) return;
    if (reload) {
        if (base[animation + ImageValue(0x41D, 0x3FD)] & 0x20) return;
        const uint32_t duration = Word(base, data);
        if (!duration || duration >= 0x7F800000 || Word(base, layer + 76) != duration) return;
    }
    const unsigned fire = base[animation + ImageValue(0x5E, 0x88)];
    if (base[animation + ImageValue(0x5C, 0x86)] > 8 || !HeldPair(base, animation, fire)) return;
    ctx.r[4] = ((base[animation + ImageValue(0x58, 0x8E)] & ImageValue(0xFF, 0x20)) ? 0xA09 : 0x9FF) + fire;
    ctx.r[6] = 0; // static upper-body pose, like 822404CC
}

void BlendFreeAimReturn(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_stance;
    // 82241FA8 selects 2601..2618 for standing/crouched reloads, 82241EE0
    // selects 2619/2620. The native transition will snapshot the outgoing pose
    // before loading the requested layer. Only extend its visual crossfade.
    const uint32_t next = uint32_t(ctx.r[30]), animation = uint32_t(ctx.r[31]);
    constexpr float blend = 0.15f;
    if (next < 0x9FF || next > 0xA12 || !(ctx.f[1] >= 0 && ctx.f[1] < blend) ||
        !Animation(base, animation)) return;
    const uint32_t previous = ppc_ld16(base + animation + ImageValue(0x418, 0x3F8));
    const unsigned fire = base[animation + ImageValue(0x5E, 0x88)];
    const bool swap = previous >= 2401 && previous <= 2404 && MovingReturn(base, animation, 6);
    if ((!swap && (previous < 2601 || previous > 2620)) || fire > 9 ||
        (next != 0x9FF + fire && next != 0xA09 + fire) || !StaticPose(base, animation, next)) return;
    ctx.f[1] = blend;
}

void HoldFreeAimRecovery(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_stance;
    if (!base || sampling) return;
    const uint32_t job = uint32_t(ctx.r[4]);
    if ((job & 3) || !Readable(job, 0x28)) return;
    const uint32_t cache = Word(base, job + 0x24);
    if (cache < 8) return;
    const uint32_t layer = cache - 8;
    if ((layer & 15) || !Readable(layer, 0xB0)) return;
    uint32_t animation = 0;
    for (uint32_t offset : {ImageValue(0x370, 0x350), ImageValue(0x420, 0x400)})
        if (layer >= offset && Animation(base, layer - offset)) { animation = layer - offset; break; }
    if (!animation) return;
    const unsigned fire = base[animation + ImageValue(0x5E, 0x88)];
    const uint32_t clip = ppc_ld16(base + layer + 0xA8);
    if (fire > 9 || (clip != 0x9EB + fire && clip != 0x9F5 + fire)) return;
    if (animation > UINT32_MAX - (ImageValue(0x4C30, 0x4064) - ImageValue(0x19A0, 0x11D0))) return;
    const uint32_t state = animation - ImageValue(0x19A0, 0x11D0) + ImageValue(0x4C30, 0x4064);
    if (!Readable(state, 8) || Word(base, state) != ImageValue(0x8208C800, 0x8208EA70)) return;
    const uint32_t token = Word(base, state + 4);
    if (token != ImageValue(0x82E52A96, 0x82EE8C4F) && token != ImageValue(0x82E52A98, 0x82EE8C51)) return;

    const uint32_t sp = uint32_t(ctx.r[1]), output = Word(base, job + 0xC);
    const uint32_t layout = Word(base, job + 0x18), data = Word(base, job + 0x1C);
    if ((sp & 15) || sp < 0x2000 || !Readable(sp - 0x2000, 0x1000) || (output & 15) ||
        !Readable(output, 56 * 16) || (layout & 3) || !Readable(layout, 0x14) || Word(base, layout) != 55 ||
        ctx.r[16] != uint64_t(output) + 55 * 16 || (data & 3) || !Readable(data, 0x10) ||
        ppc_ld16(base + data + 6) != 55 || Word(base, layer) != data)
        return;
    const uint32_t scratch = sp - 0x2000;
    const auto outside = [scratch](uint32_t at, uint32_t size) {
        return Readable(at, size) && (uint64_t(at) + size <= scratch || at >= scratch + 0x1000);
    };
    const uint32_t tracks = Word(base, data + 0xC), translation = Word(base, data + 8);
    const uint32_t scale_offset = (Word(base, layout + 0x10) << 4) & 0xFFFFFFF0u;
    if (scale_offset > UINT32_MAX - ImageValue(0x8305DEA0, 0x83082D10) || !outside(ImageValue(0x8305DEA0, 0x83082D10) + scale_offset, 16)) return;
    if (!outside(ImageValue(0x83058D00, 0x8307DB70), 0xA0) || !outside(job, 0x28) || !outside(layout, 0x14) || !outside(data, 0x10) ||
        !outside(output, 56 * 16) || !outside(cache, 64) || !outside(tracks, 55 * 4) ||
        !outside(translation, 32)) return;
    for (unsigned bone = 0; bone < 55; ++bone) {
        const uint32_t key = Word(base, tracks + 4 * bone);
        if (!outside(key, 48) || ppc_ld16(base + key + 8) != 0 ||
            !(ppc_half_to_float(ppc_ld16(base + key + 18)) > 0) ||
            (ppc_ld16(base + key + 18) & 0x7C00) == 0x7C00) return;
        for (unsigned offset : {0u, 10u})
            for (unsigned component = 0; component < 4; ++component)
                if ((ppc_ld16(base + key + offset + component * 2) & 0x7C00) == 0x7C00) return;
    }

    Sampling scope(base, scratch);
    const uint32_t duplicate = scratch + 0x900, isolated_cache = scratch + 0x940, isolated_output = scratch + 0x980;
    std::memcpy(base + duplicate, base + job, 0x28);
    std::memset(base + isolated_cache, 0, 64);
    ppc_st32(base + duplicate + 0xC, isolated_output);
    ppc_st32(base + duplicate + 0x24, isolated_cache);
    ppc_st16(base + duplicate + 4, 0);
    ppc_st32(base + duplicate + 8, 0);
    PPCContext call = ctx;
    call.r[1] = scratch + 0x800;
    call.r[3] = duplicate;
    // Resample rotations with the original pure sampler. Its shared key cache and
    // root translation must keep advancing, so neither original job nor clip time is changed.
    __imp__sub_8233CCF0(call, base);
    for (unsigned component = 0; component < 55 * 4; ++component)
        if ((Word(base, isolated_output + component * 4) & 0x7F800000) == 0x7F800000) return;

    // Recovery starts at the end of recoil. Ease that sample into the same
    // standing/crouched 107/207 pose as ready, using the original job clock.
    const uint32_t held = StaticPose(base, animation, clip + (0x9FF - 0x9EB));
    const float phase = ppc_ldf32(base + job + 8);
    if (held && phase > 0 && std::isfinite(phase)) {
        const uint32_t poses = Word(base, held + 12);
        if (!outside(poses, 55 * 4)) return;
        const float t = std::min(phase / .15f, 1.f);
        const float weight = t * t * (3.f - 2.f * t);
        for (unsigned bone = 0; bone < 55; ++bone) {
            const uint32_t key = Word(base, poses + 4 * bone);
            if (!outside(key, 20) || ppc_ld16(base + key + 8) != 0 ||
                std::memcmp(base + key, base + key + 10, 8)) return;
            uint8_t* rotation = base + isolated_output + 16 * bone;
            float from[4], to[4], dot = 0, length = 0;
            for (unsigned i = 0; i < 4; ++i) {
                from[i] = ppc_ldf32(rotation + i * 4);
                to[i] = ppc_half_to_float(ppc_ld16(base + key + i * 2));
                dot += from[i] * to[i];
                length += to[i] * to[i];
            }
            if (!(length > .98f && length < 1.02f)) return;
            // Normalized lerp along the shorter arc, including opposite key signs.
            length = 0;
            for (unsigned i = 0; i < 4; ++i) {
                to[i] = from[i] * (1 - weight) + to[i] * (dot < 0 ? -weight : weight);
                length += to[i] * to[i];
            }
            if (!(length > .01f && std::isfinite(length))) return;
            const float scale = 1.f / std::sqrt(length);
            for (unsigned i = 0; i < 4; ++i) ppc_stf32(rotation + i * 4, to[i] * scale);
        }
    }
    std::memcpy(base + output, base + isolated_output, 55 * 16);
}
