#include "../common/title_update.h"
#include "kernel/kernel.h"
#include <cstring>

// This guest frame broadcasts 140 bytes starting at sp+96. The native fields
// leave sp+140..171 and sp+234..235 untouched. Start with an empty wire buffer
// before the guest writes the name, address and session data.
void InitializeSystemLinkReply(PPCContext& ctx, uint8_t* base) {
    const auto& image = kernel::LoadedImage();
    if (!base || base != kernel::g_base || image.title_id != 0x4D5307DC ||
        !image.Contains(crackdown::ImageValue(0x82462BD8, 0x824B5130), 0xE8) || kernel::R32(crackdown::ImageValue(0x82462BD8, 0x824B5130)) != 0x9421FEE0 ||
        kernel::R32(crackdown::ImageValue(0x82462CA0, 0x824B51F8)) != 0x38A0008C || kernel::R32(crackdown::ImageValue(0x82462CAC, 0x824B5204)) != 0x38810060 ||
        ctx.r[1] < mem::kStackBase || ctx.r[1] > mem::kStackEnd - 288 || (ctx.r[1] & 15)) return;
    const auto sp = uint32_t(ctx.r[1]);
    if (mem::IsCommitted(sp) && mem::IsCommitted(sp + 235) && kernel::R32(sp) == sp + 288)
        std::memset(base + sp + 96, 0, 140);
}
