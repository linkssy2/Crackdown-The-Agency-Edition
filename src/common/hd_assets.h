#pragma once
#include "gpu/texturedumper.h"
#include "hd_cartography.h"
#include "hd_finish.h"
#include "hd_font.h"
#include "hd_hud.h"
#include "hd_xui.h"

namespace crackdown {
inline bool HdCandidate(const xenos::TextureFetch& t) {
    using enum xenos::TexFormat;
    switch (t.format) {
    case k_8: return HdHudCandidate(t.width,t.height);
    case k_8_8_8_8: return HdXuiCandidate(t.width,t.height);
    case k_DXT2_3: return HdFontCandidate(t.width,t.height);
    case k_DXT1: case k_DXT4_5: case k_5_6_5:
        if (t.mip_max || t.mip_base) return false;
        if (t.format == k_DXT1 && t.width == 2048 && t.height == 2048) return true;
        return HdHudSpriteCandidate(t.width,t.height,t.format==k_DXT1 ? DXGI_FORMAT_BC1_UNORM :
            t.format==k_DXT4_5 ? DXGI_FORMAT_BC3_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM);
    default: return false;
    }
}
inline bool HdAsset(const gpu::texturedumper::Image& source, gpu::texturedumper::Image& out) {
    if (source.levels.empty()) return false;
    const auto w=source.width, h=source.height;
    const auto& pixels=source.levels[0].px;
    switch (source.format) {
    case DXGI_FORMAT_BC2_UNORM: return HdFont(w,h,pixels,out);
    case DXGI_FORMAT_R8_UNORM:
        if (!HdHud(w,h,pixels,out)) return false;
        break;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        if (HdXui(w,h,pixels,out)) return true;
        [[fallthrough]];
    case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC3_UNORM:
        if (source.format == DXGI_FORMAT_BC1_UNORM && HdCartography(w,h,pixels,out)) return true;
        if (!HdHudSprite(w,h,source.format,pixels,out)) return false;
        break;
    default: return false;
    }
    PaintHud(out);
    return true;
}
}
