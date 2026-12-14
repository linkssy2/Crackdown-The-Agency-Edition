#include "../common/title_update.h"
#include "kernel/kernel.h"
#include <atomic>
#include <cstring>

using crackdown::ImageValue;

namespace {
bool FlashDrawVerified() {
    static const bool verified = [] {
        const auto& image = kernel::LoadedImage();
        if (image.title_id != 0x4D5307DC || image.base != 0x82000000 || image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
        constexpr struct { uint32_t pc, word; } disc[] = {
            {0x820DAEEC, 0x825EC5C0}, {0x820DAEF0, 0x825ECB98}, {0x820DAEF4, 0x825ECC98},
            {0x825ECAC4, 0x997F00B0}, {0x825ECC4C, 0x7C002C0E}, {0x825ECC68, 0x7DA041CE},
            {0x825ED160, 0x480C5E09}, {0x825ED638, 0x80FEFFFC}, {0x825ED63C, 0x80DE0008},
            {0x825ED640, 0x480CC9B9}, {0x825ED644, 0x81730000}, {0x825ED648, 0x3BBD0001},
        }, update[] = {
            {0x820E3A34, 0x8265D560}, {0x820E3A38, 0x8265DB38}, {0x820E3A3C, 0x8265DC38},
            {0x8265DA64, 0x997F00B0}, {0x8265DBEC, 0x7C002C0E}, {0x8265DC08, 0x7DA041CE},
            {0x8265E100, 0x480DE201}, {0x8265E5D8, 0x80FEFFFC}, {0x8265E5DC, 0x80DE0008},
            {0x8265E5E0, 0x480E4DB1}, {0x8265E5E4, 0x81730000}, {0x8265E5E8, 0x3BBD0001},
        };
        for (const auto& check : (crackdown::tu6 ? update : disc))
            if (!image.Contains(check.pc, 4) || kernel::R32(check.pc) != check.word) return false;
        return true;
    }();
    return verified;
}

bool Readable(uint32_t at, uint32_t bytes) {
    if (!at || (at & 3) || at > UINT32_MAX - bytes) return false;
    for (uint64_t p = at & ~(mem::kPage - 1); p < uint64_t(at) + bytes; p += mem::kPage)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}
}

// The line and star finish before their sibling dust. Their final color
// still has white RGB, which survives MAX blending even when opacity is zero.
bool SkipExpiredFlash(PPCContext& ctx, uint8_t* base) {
    if (!base || ctx.r[4] != 6 || ctx.r[5] != 0) return false;
    const bool star = ctx.r[6] == 59 && ctx.r[7] == 31;
    if (!star && !(ctx.r[6] == 0 && ctx.r[7] == 59)) return false;
    if (!FlashDrawVerified()) return false;
    const auto device = uint32_t(ctx.r[3]), node = uint32_t(ctx.r[25]);
    // Require agreement between the color key, published node and VS c15.w.
    if (!Readable(node, 480) || kernel::R32(node) != ImageValue(0x820DAEE8, 0x820E3A30) ||
        !Readable(device, 0x800)) return false;
    const auto desc = kernel::R32(node + 476), offset = star ? 0x370u : 0x200u;
    if (desc <= offset || !Readable(desc, 12) || kernel::R32(desc) != 2 ||
        kernel::R32(desc + 4) || kernel::R32(desc + 8) != unsigned(star)) return false;
    const uint32_t header = desc - offset;
    if (!Readable(header, 0x118)) return false;
    constexpr uint32_t words[] = {13, 0, 3, 0, 1, 0, 3, 2, 0, 2, 0, 15, 4704, 4704, 1848, 180};
    for (unsigned i = 0; i < 16; ++i)
        if (kernel::R32(header + 4 * i) != words[i]) return false;
    const auto names = [&](const auto& line, const auto& burst) {
        return !std::memcmp(base + header + 0xC0, line, sizeof(line)) &&
               !std::memcmp(base + header + 0x100, burst, sizeof(burst));
    };
    if (!names("Gun_R190_LineANIM.dds", "Gun_R190_StarANIM.dds") &&
        !names("Gun_R190_N_LineANIM.dds", "Gun_R190_N_StarANIM.dds")) return false;
    const bool expired = !base[node + 176] && !kernel::R32(node + 236) && !kernel::R32(device + 0x7FC);
    static std::atomic_flag reported[2][2]{};
    auto& flag = reported[star][expired];
    if (!flag.test(std::memory_order_relaxed) && !flag.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown flash %s alpha=%u skipped=%u", star ? "star" : "line", unsigned(base[node + 176]), unsigned(expired));
    return expired;
}
