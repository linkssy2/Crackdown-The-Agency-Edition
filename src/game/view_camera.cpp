#include "distant_layout.h"
#include "../common/graphics_quality.h"
#include "app/app.h"
#include <cmath>

namespace {
using crackdown::ImageValue;

bool CameraLayout() {
    static const bool match = crackdown::DistantLayoutMatches({
        {0x8228506C, 0x822ABE9C, 0x817D0000},
        {0x82285120, 0x822ABF50, 0xEC0D0032},
        {0x82285124, 0x822ABF54, 0xC1AAA498, 0xC1AAACB8},
        {0x82285138, 0x822ABF68, 0xEDAD0032},
        {0x82295DAC, 0x822BE4E4, 0xEDAC0372},
        {0x82295DB0, 0x822BE4E8, 0xC184A498, 0xC184ACB8},
        {0x82295DB8, 0x822BE4F0, 0xD1A10058},
        {0x822967F0, 0x822BEF28, 0xEC0D0032},
        {0x822967F4, 0x822BEF2C, 0xC1A7A498, 0xC1A7ACB8},
        {0x82296818, 0x822BEF50, 0xED2D0032},
    });
    return match;
}

bool WordAt(uint64_t address, uint32_t& value) {
    if (!address || address > UINT32_MAX - 3 || (address & 3) || !mem::IsCommitted(uint32_t(address)))
        return false;
    value = kernel::R32(uint32_t(address));
    return true;
}

bool LocalView(uint64_t camera) {
    // The player's active camera points back to the player on foot and in a car.
    uint32_t scripted, mode, player, active, owner;
    return camera && camera <= UINT32_MAX &&
        WordAt(ImageValue(0x82DE3EA8, 0x82E7B344), scripted) && !scripted &&
        WordAt(ImageValue(0x82DE3F90, 0x82E7B43C), mode) && mode != 2 && mode != 4 &&
        WordAt(ImageValue(0x82DE3F3C, 0x82E7B3DC), player) && player &&
        WordAt(uint64_t(player) + ImageValue(0x163C, 0x1E80), active) && active == camera &&
        WordAt(camera + ImageValue(0x1640, 0x1650), owner) && owner == player;
}

// The title computes vertical span as 0.75 * tan(zoom * angle / 2). Scale
// this local result once, leaving its zoom, saved camera and timing untouched.
void AdjustView(double& vertical, double& aspect, uint64_t source, bool buffered) {
    const auto percent = crackdown::active_fov_percent.load(std::memory_order_relaxed);
    const float output = app::PresentationAspect();
    if ((percent == 100 && output == app::kOriginalAspect) ||
        aspect != app::kOriginalAspect || !std::isfinite(vertical) || vertical <= 0 ||
        !CameraLayout()) return;
    if (output >= app::kOriginalAspect && output <= 32.f / 9) aspect = output;
    if (percent == 100 || percent < 75 || percent > 125 || percent % 5) return;
    uint32_t camera = 0;
    if (buffered && !WordAt(source, camera)) return;
    const float scaled = float(vertical * percent / 100.);
    if (std::isfinite(scaled) && scaled > 0 && LocalView(buffered ? camera : source)) vertical = scaled;
}
}

void AdjustRenderedView(PPCContext& ctx, uint8_t*) {
    AdjustView(ctx.f[0], ctx.f[13], ctx.r[29], true);
}

void AdjustFrustumView(PPCContext& ctx, uint8_t*) {
    AdjustView(ctx.f[13], ctx.f[12], ctx.r[31], false);
}

void AdjustProjectedView(PPCContext& ctx, uint8_t*) {
    AdjustView(ctx.f[0], ctx.f[13], ctx.r[31], false);
}
