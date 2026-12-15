#include "../common/title_update.h"
#include "cpu/ppc_ops.h"
#include "xdk/immediate_query.h"

// The first device idle call in movie teardown precedes BinkClose. The guest
// ring wait alone cannot protect a final quad still deferred on the host.
PPC_EXTERN_FUNC(__imp__sub_826BB7D8);
PPC_FUNC(sub_826BB7D8) {
    if (ctx.lr == crackdown::ImageValue(0x82625B68, 0x82697D48))
        d3d::FinishImmediateReads(uint32_t(ctx.r[3]));
    __imp__sub_826BB7D8(ctx, base);
}
