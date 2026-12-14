#include "../common/title_update.h"
#include "../common/intro_skip.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"
#include <atomic>

namespace startup_skip {
// Arm only after the native loading barrier and complete frontend initializer.
// Bind the one-shot prompt to that frontend; later title/attract entry is native.
std::atomic<uint64_t> prompt_phase{0}; // 0 unseen, (frontend << 2) | 1 armed, 2 consumed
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
bool StaticCard(const uint8_t* base, uint64_t updater) {
    if (!base || updater > UINT32_MAX || (updater & 3) || !Readable(uint32_t(updater), 0x8C)) return false;
    const uint32_t state = Word(base, uint32_t(updater) + 0x88);
    return state >= 6 && state <= 8;
}
bool TitleReady(const uint8_t* base) {
    if (!Readable(crackdown::SceneManagerSlot(), 4)) return false;
    const uint32_t manager = Word(base, crackdown::SceneManagerSlot());
    if (!Readable(manager, 0x30)) return false;
    const uint32_t begin = Word(base, manager + 0x28), end = Word(base, manager + 0x2C);
    if (!begin || end < begin || end - begin < 12 || (end - begin) % 12 ||
        end - begin > 12 * 128 || !Readable(end - 4, 4)) return false;
    const uint32_t scene = Word(base, end - 4);
    if (!Readable(scene, 0x88) || Word(base, scene + 0x80) != 11) return false;
    const uint32_t wrapper = Word(base, scene + 0x84);
    return Readable(wrapper, 8) && Word(base, wrapper + 4) != 0;
}
}

void SkipStartupCardWarmup(PPCContext& ctx, uint8_t* base) {
    if (crackdown::gSkipIntro && startup_skip::StaticCard(base, ctx.r[31]) &&
        ctx.r[11] >= 2 && ctx.r[11] < 30)
        ctx.r[11] = 30; // Keep the first native clock seed before evaluating elapsed time.
}

void SkipStartupCardDuration(PPCContext& ctx, uint8_t* base) {
    if (crackdown::gSkipIntro && startup_skip::StaticCard(base, ctx.r[31]))
        ctx.f[31] = -1.0; // Expire through native Advance; never select terminal10 early.
}

void ArmStartupPrompt(PPCContext& ctx, uint8_t* base) {
    using namespace startup_skip;
    if (!crackdown::gSkipIntro || !base || ctx.r[30] > UINT32_MAX || (ctx.r[30] & 3) ||
        !Readable(uint32_t(ctx.r[30]), 0x10) || !Readable(crackdown::ImageValue(0x82DE450A, 0x82E7BA07), 1) || base[crackdown::ImageValue(0x82DE450A, 0x82E7BA07)]) return;
    uint64_t unseen = 0;
    prompt_phase.compare_exchange_strong(unseen, (ctx.r[30] << 2) | 1, std::memory_order_relaxed);
}

// The original entry has created screen11 and entered state2. Use its native
// user0/profile path once; do not change persistent mode, input or profile data.
void SkipStartupPrompt(PPCContext& ctx, uint8_t* base) {
    using namespace startup_skip;
    if (!crackdown::gSkipIntro || !base || ctx.r[31] > UINT32_MAX || (ctx.r[31] & 3) ||
        !Readable(uint32_t(ctx.r[31]), 0x10) || Word(base, uint32_t(ctx.r[31]) + 0xC) != 2 ||
        !Readable(crackdown::ImageValue(0x82DE450A, 0x82E7BA07), 1) || base[crackdown::ImageValue(0x82DE450A, 0x82E7BA07)] || !TitleReady(base)) return;
    uint64_t armed = (ctx.r[31] << 2) | 1;
    if (prompt_phase.compare_exchange_strong(armed, 2, std::memory_order_relaxed) && !ctx.r[11])
        ctx.r[11] = 1;
}
