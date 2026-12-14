#include "../common/title_update.h"
#include "../common/input.h"
#include "cpu/ppc_context.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"

// The default disc maps B to three independent actions. A PC hold has
// already lasted 250 ms. Credit both timed actions so a release cannot
// turn pickup into a kick. Drop still sees the original press edge.
void CreditKeyboardPickupHold(PPCContext& ctx, uint8_t* base) {
    const int port = crackdown::KeyboardPickupPort();
    if (port < 0 || port > 3 || !base || !(ctx.f[0] >= 0 && ctx.f[0] < .25)) return;
    const auto readable = [](uint32_t a, uint32_t n) {
        return a && !(a & 3) && a <= UINT32_MAX - n && mem::IsCommitted(a) &&
               mem::IsCommitted(a + n - 1);
    };
    const auto word = [base](uint32_t a) { return ppc_ld32(base + a); };
    if (!readable(crackdown::ImageValue(0x82D94D34, 0x82E27C10), 168) || !readable(crackdown::ImageValue(0x82DE3F90, 0x82E7B43C), 4) ||
        word(crackdown::ImageValue(0x82DE3F90, 0x82E7B43C)) == 2 || word(crackdown::ImageValue(0x82DE3F90, 0x82E7B43C)) == 4) return;
    const uint32_t manager = word(crackdown::ImageValue(0x82D94DD8, 0x82E27CB4));
    if (!readable(manager, 32) || !base[manager + 28] || word(manager + 24) != uint32_t(port)) return;
    const uint32_t provider = word(manager + 20);
    if (!readable(provider, 4) || word(provider) != crackdown::ImageValue(0x820AB074, 0x820B1824) || provider > UINT32_MAX - 8868) return;
    const uint32_t pad = provider + 4 + 2216 * port;
    if (!readable(pad, 2216)) return;
    const uint32_t pickup = word(crackdown::ImageValue(0x82D94DC0, 0x82E27C9C)), kick = word(crackdown::ImageValue(0x82D94D34, 0x82E27C10));
    const uint32_t map = word(pad + 8);
    if (!map || map > UINT32_MAX - 24 * 80 || pickup >= 80 || kick >= 80 || pickup == kick) return;
    const auto timer = [&](uint32_t action, uint32_t type) -> uint32_t {
        const uint32_t entry = map + 24 * action;
        if (!readable(entry, 24) || word(entry + 16) != 267 || word(entry + 20)) return 0;
        const uint32_t t = word(entry + 12);
        return readable(t, 104) && word(t) == type && ppc_ldf32(base + t + 96) == .25f ? t : 0;
    };
    // Both timers must describe the same button, or a modified mapping
    // could receive both the pickup and kick on one release.
    const uint32_t hold = timer(pickup, crackdown::ImageValue(0x820AAD58, 0x820B1508)), tap = timer(kick, crackdown::ImageValue(0x820AAD98, 0x820B1548));
    if (!hold || !tap) return;
    const uint32_t slot = uint32_t(ctx.r[30]), current = uint32_t(ctx.r[31]);
    if ((slot == pad + 492 + 20 * pickup && current == hold) ||
        (slot == pad + 492 + 20 * kick && current == tap)) ctx.f[0] = .25;
}
