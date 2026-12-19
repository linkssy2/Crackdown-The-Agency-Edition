#pragma once

#include "title_update.h"
#include "../../third_party/rexliveless/src/guest.h"

namespace crackdown {
// The session caches and rechecks the local save owner's name. A different
// name restarts the title, even when only the Guide account changed. The
// other callers of the same helper need the actual online gamertag.
inline bool SessionProfileRead(const PPCContext& ctx) {
    using rexglue_guide::guest::ValidRange;
    if (uint32_t(ctx.r[3]) != 0 || uint32_t(ctx.r[5]) != 16 ||
        uint32_t(ctx.lr) != ImageValue(0x82418528, 0x824673CC)) return false;
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
    // Both helpers save LR at caller SP - 8 before allocating 208 bytes.
    const uint32_t sp = uint32_t(ctx.r[1]);
    if ((sp & 15) || !ValidRange(sp, 208) || kernel::R32(sp) != sp + 208 ||
        !ValidRange(uint32_t(ctx.r[4]), 16)) return false;
    const uint32_t caller = kernel::R32(sp + 200);
    return caller == ImageValue(0x8266C934, 0x826E776C) || caller == ImageValue(0x8266E35C, 0x826E9964);
}

inline void InstallSessionProfile() {
    constexpr uint32_t ordinal = 0x20E;  // XamUserGetName
    static const auto guide = kernel::FindExport(kernel::Library::Xam, ordinal);
    static const auto local = rexglue_guide::guest::Original("__imp__XamUserGetName");
    if (!guide || !local) return;
    kernel::RegisterExport(kernel::Library::Xam, ordinal, [](PPCContext& ctx, uint8_t* base) {
        (SessionProfileRead(ctx) ? local : guide)(ctx, base);
    });
}
}  // namespace crackdown
