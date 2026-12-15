#include "../common/title_update.h"
#include "cpu/ppc_ops.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/immediate_query.h"

// The first device idle call in movie teardown precedes BinkClose. The guest
// ring wait alone cannot protect a final quad still deferred on the host.
PPC_EXTERN_FUNC(__imp__sub_826BB7D8);
PPC_FUNC(sub_826BB7D8) {
    if (ctx.lr == crackdown::ImageValue(0x82625B68, 0x82697D48))
        d3d::FinishImmediateReads(uint32_t(ctx.r[3]));
    __imp__sub_826BB7D8(ctx, base);
}

// Gameplay and movie tracks sample Audio > Subtitles when queued. Recheck
// at ST_cDisplay::Render so an active track can keep time silently after Off.
PPC_EXTERN_FUNC(__imp__sub_8256B698);
PPC_FUNC(sub_8256B698) {
    const uint32_t profile = kernel::R32(crackdown::ImageValue(0x835D47F8, 0x835FC0E0));
    const uint32_t offset = crackdown::ImageValue(0x6BD, 0x7F5);
    if (profile && profile <= UINT32_MAX - offset && mem::IsCommitted(profile + offset) &&
        kernel::R8(profile + offset) == 0)
        return;
    __imp__sub_8256B698(ctx, base);
}
