#include "hd_hud.h"
#include "hd_dial.h"
#include "gpu/texturedumper.h"

#include <algorithm>

namespace crackdown {
namespace {
using gpu::texturedumper::Image;

// HUD/hudtextures.tpk in global.dff. FNV-1a of the full unpacked R8
// level, including gutters. Some masks use discrete shader input values.
struct Mask {
    uint16_t width, height;
    uint64_t hash;
    bool discrete = false;
};
constexpr Mask masks[] = {
    {256, 2720, 0xD0BB3B53257AAC71}, // weapons_secondary
    {256, 2176, 0xF8D10E70C9E07DC0}, // weapons_primary
    {256, 1536, 0x2A9F6F560D8A5526}, // map
    {256, 1408, 0xE75ED04D340BE7B4}, // vehicle
    {256, 1378, 0xEB2817FCBA3825B9}, // weapons
    {640, 360, 0xBF4EE22B7714CEF2}, // Snipe_DarkBackground
    {256, 608, 0xAA56A47ADA5C2235}, // HealthArmourStrip
    {64, 1664, 0xD98737C36D52E7CA}, // EnforcerRatingIcons
    {128, 768, 0xEAA4CC2DFBE89D55}, // SkillStrip
    {128, 576, 0x76FE54B922F62A5A}, // skillstripglows
    {192, 288, 0xDBC2E4241CF4DD55}, // FusionBar
    {64, 704, 0x2DD4CA4EB7FE6D42}, // GangIcons
    {192, 128, 0xDCB772E99F2AE6E0}, // AchievementBar
    {32, 512, 0x2293D15465B53705, true}, // scanstrip
    {64, 256, 0x6E92541CEEFD5667}, // PercentageBox
    {176, 64, 0x629AF5C20511E9BA, true}, // ExtraHealth4
    {176, 64, 0x875465766452D7EA}, // AgentHealth
    {176, 64, 0x7C6A95F6D5017A57, true}, // SubTargetHumanSurround
    {176, 64, 0xEB7F576D2233485C, true}, // SubTargetArmLeft
    {176, 64, 0x0244A506CBBB1142, true}, // SubTargetArmRight
    {176, 64, 0xFDCA2AE20DCE3E2B, true}, // SubTargetBody
    {176, 64, 0xE48F6AC06EF21637, true}, // SubTargetLeg
    {176, 64, 0xCB179CD0FBB6CC3B, true}, // SubTargetHead
    {176, 64, 0x1A41A06308735FBA, true}, // SubTargetCarSurround
    {176, 64, 0xC7BD2ECA9641A256, true}, // SubTargetCar
    {176, 64, 0xCBCDFA6B456F6630, true}, // SubTargetPassenger
    {176, 64, 0x49D6BB83C88BA2BF, true}, // SubTargetPetrolCap
    {176, 64, 0xC4B889BBF952DB65, true}, // SubTargetWheel
    {176, 64, 0x73D83837EAA69CBB}, // HealthBar
    {176, 64, 0xEFB943480F9CB4E0}, // HealthSurround
    {176, 64, 0xC208CEB2DEDCA926, true}, // ExtraHealth1Background
    {176, 64, 0x76916F4B6E5DBBAB, true}, // ExtraHealth1Bracket
    {176, 64, 0x50BE00FE88B35FD8, true}, // ExtraHealth1
    {176, 64, 0x83B0E2640D86DD12, true}, // ExtraHealth2
    {176, 64, 0x5AF5C1BF1EECBD70, true}, // ExtraHealth3
    {176, 64, 0xD1203EE16CD9B243, true}, // BossHealthSurround
    {176, 64, 0xD2CABA513FC556CF}, // LaMuertaBossHealth
    {176, 64, 0x64C388E13D2A8A11}, // VolkBossHealth
    {176, 64, 0x64EE9F9A5CA6BD20}, // CorpBossHealth
    {64, 128, 0x76A5512ADBF2FC3B}, // NetConnection
    {32, 256, 0x2E0EC54864A107DE}, // map_icons
    {180, 32, 0x5ED17EEF9EC7F33D, true}, // CircularTargetPiece
    {16, 288, 0xA603263C4A384089, true}, // box_background
    {16, 256, 0x3EDCBBCC5B26437B}, // box
    {16, 256, 0x177D788CDC80EEE7}, // boxglows
    {20, 20, 0x7032F6303FE77F19}, // SubTarget_Selected
    {20, 20, 0x9A1AB865B1A71BC1}, // SubTarget_Unselected
    {7, 7, 0x37C34013D721F8AF}, // reticule_inner
};

// The renderer has already converted the 565 images to RGBA8, but BC
// sprites are still in unpacked block rows. The world map is separate.
struct Sprite {
    uint16_t width, height;
    DXGI_FORMAT format;
    uint64_t hash;
};
constexpr Sprite sprites[] = {
    {550, 550, DXGI_FORMAT_R8G8B8A8_UNORM, 0x17A9213D1995EAF0}, // Snipe_Overlay_1
    {550, 550, DXGI_FORMAT_R8G8B8A8_UNORM, 0x01D8E26707CFDC0D}, // Snipe_Rotate
    {640, 360, DXGI_FORMAT_R8G8B8A8_UNORM, 0xD7D3CC34B8637637}, // Snipe_Mainpanel
    {256, 192, DXGI_FORMAT_BC1_UNORM, 0xCFE36A31E37B359B}, // Achievements_Missions
    {780, 52, DXGI_FORMAT_BC3_UNORM, 0xA4D6935E576C6CD6}, // BossIcons
    {256, 128, DXGI_FORMAT_BC1_UNORM, 0xF615BCDF96CFB14D}, // Achievements_Driving
    {256, 128, DXGI_FORMAT_BC1_UNORM, 0x1D1EE45F13A132CD}, // Achievements_Explosives
    {128, 128, DXGI_FORMAT_BC1_UNORM, 0xC13518BE1C23BE4E}, // Achievements_Random
    {128, 128, DXGI_FORMAT_BC1_UNORM, 0x904A62BA07BF9DD3}, // Achievements_Athletics
    {128, 128, DXGI_FORMAT_BC1_UNORM, 0x687A669B66A3D245}, // Achievements_Exploration
    {128, 128, DXGI_FORMAT_BC1_UNORM, 0xF475198483BFD392}, // Achievements_Fighting
    {128, 128, DXGI_FORMAT_BC1_UNORM, 0xC347C78DC2D5D5E2}, // Achievements_Firearms
    {64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0xDEFEF79C6C0E758A}, // LaughinBoy
    {64, 64, DXGI_FORMAT_BC1_UNORM, 0x414F3F5ECCBDC07F}, // ACHIEVEMENT_RACE_DRIVER
    {64, 64, DXGI_FORMAT_BC1_UNORM, 0x7BEB93F6C3AEC6CA}, // ACHIEVEMENT_RACE_RUNNER
    {64, 64, DXGI_FORMAT_BC1_UNORM, 0x95C1917A88B2D30E}, // ACHIEVEMENT_RAMPAGE
    {64, 64, DXGI_FORMAT_BC1_UNORM, 0x5C71A78D524A21F3}, // TIME_TRIAL
    {64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0x34A12BD88C91565C}, // MonkeyBoy
    {68, 12, DXGI_FORMAT_BC1_UNORM, 0x990FC13EE33942C7}, // Reticule_Inner_RingSmall
};

uint64_t Hash(std::span<const uint8_t> bytes) {
    uint64_t hash = 14695981039346656037ull;
    for (uint8_t byte : bytes) hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

template<unsigned channels>
Image Expand(unsigned w, unsigned h, std::span<const uint8_t> bytes, bool discrete = false) {
    Image out{channels == 1 ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM, 2 * w, 2 * h};
    const unsigned pitch = w * channels;
    auto& top = out.levels.emplace_back();
    top.pitch = 2 * pitch;
    top.px.resize(top.pitch * out.height);
    for (unsigned y = 0; y < h; ++y) {
        const auto* row = bytes.data() + y * pitch;
        const auto* above = y ? row - pitch : row;
        const auto* below = y + 1 < h ? row + pitch : row;
        for (unsigned x = 0; x < pitch; ++x) {
            auto* dst = top.px.data() + 2 * y * top.pitch + 2 * x - x % channels;
            const int c = row[x];
            int a = 0, b = 0;
            if (!discrete && c && c != 255) {
                const int l = x >= channels ? row[x - channels] : c;
                const int r = x + channels < pitch ? row[x + channels] : c;
                const int u = above[x], d = below[x];
                const int low = std::min({l, r, u, d, c}), high = std::max({l, r, u, d, c});
                const int limit = std::min(c - low, high - c);
                // Reconstruct at +/- 1/4 texel from the centered gradient.
                // Increase contrast at sharp edges, bounded by adjacent values.
                const int gain = 256 + high - low;
                a = std::clamp(((r - l) + (d - u)) * gain / 2048, -limit, limit);
                b = std::clamp(((r - l) - (d - u)) * gain / 2048, -limit, limit);
            }
            // Opposite corners cancel exactly. Each texel retains its average
            // coverage, and empty gutters and solid interiors remain exact.
            dst[0] = uint8_t(c - a);
            dst[channels] = uint8_t(c + b);
            dst[top.pitch] = uint8_t(c - b);
            dst[top.pitch + channels] = uint8_t(c + a);
        }
    }
    auto& original = out.levels.emplace_back();
    original.pitch = pitch;
    original.px.assign(bytes.begin(), bytes.end());
    return out;
}

// Decode only the recognized, whole-block BC1 and BC3 sprites. Keep all
// four channels in fetch order so the original shader swizzle still applies.
std::vector<uint8_t> DecodeBlocks(const Sprite& sprite, const uint8_t* block) {
    const bool bc3 = sprite.format == DXGI_FORMAT_BC3_UNORM;
    const unsigned w = sprite.width, h = sprite.height;
    std::vector<uint8_t> rgba(w * h * 4);
    for (unsigned y = 0; y < h; y += 4) {
        for (unsigned x = 0; x < w; x += 4) {
            uint8_t alpha[8]{};
            uint64_t indices = 0;
            if (bc3) {
                alpha[0] = block[0];
                alpha[1] = block[1];
                alpha[7] = 255;
                const unsigned n = alpha[0] > alpha[1] ? 7 : 5;
                for (unsigned i = 1; i < n; ++i)
                    alpha[i + 1] = uint8_t(((n - i) * alpha[0] + i * alpha[1] + n / 2) / n);
                for (unsigned i = 0; i < 6; ++i) indices |= uint64_t(block[2 + i]) << (8 * i);
                block += 8;
            }
            const unsigned first = block[0] | block[1] << 8;
            const unsigned last = block[2] | block[3] << 8;
            const bool opaque = bc3 || first > last;
            uint8_t palette[4][3]{};
            for (unsigned k = 0; k < 3; ++k) {
                const unsigned shift = k == 0 ? 11 : k == 1 ? 5 : 0;
                const unsigned max = k == 1 ? 63 : 31;
                const unsigned a = (first >> shift) & max, b = (last >> shift) & max;
                auto scale = [](unsigned v, unsigned range) { return uint8_t((255 * v + range / 2) / range); };
                palette[0][k] = scale(a, max);
                palette[1][k] = scale(b, max);
                palette[2][k] = opaque ? scale(2 * a + b, 3 * max) : scale(a + b, 2 * max);
                if (opaque) palette[3][k] = scale(a + 2 * b, 3 * max);
            }
            for (unsigned i = 0; i < 16; ++i) {
                auto* dst = rgba.data() + 4 * ((y + i / 4) * w + x + i % 4);
                const unsigned index = block[4 + i / 4] >> (2 * (i % 4)) & 3;
                std::copy_n(palette[index], 3, dst);
                dst[3] = bc3 ? alpha[indices & 7] : (opaque || index != 3 ? 255 : 0);
                indices >>= 3;
            }
            block += 8;
        }
    }
    return rgba;
}
}

bool HdHudCandidate(uint32_t width, uint32_t height) {
    for (const auto& mask : masks)
        if (width == mask.width && height == mask.height) return true;
    return false;
}

bool HdHud(uint32_t width, uint32_t height, std::span<const uint8_t> bytes, Image& result) {
    if (!HdHudCandidate(width, height) || bytes.size() != size_t(width) * height) return false;
    const uint64_t hash = Hash(bytes);
    for (const auto& mask : masks) {
        if (width == mask.width && height == mask.height && hash == mask.hash) {
            result = Expand<1>(width, height, bytes, mask.discrete);
            AddDialArt(result);
            return true;
        }
    }
    return false;
}

bool HdHudSpriteCandidate(uint32_t width, uint32_t height, DXGI_FORMAT format) {
    for (const auto& sprite : sprites)
        if (format == sprite.format && width == sprite.width && height == sprite.height) return true;
    return false;
}

bool HdHudSprite(uint32_t width, uint32_t height, DXGI_FORMAT format,
                 std::span<const uint8_t> bytes, Image& result) {
    if (!HdHudSpriteCandidate(width, height, format)) return false;
    const size_t size = size_t(width) * height;
    const bool rgba = format == DXGI_FORMAT_R8G8B8A8_UNORM;
    if (bytes.size() != (rgba ? size * 4 : format == DXGI_FORMAT_BC1_UNORM ? size / 2 : size)) return false;
    const uint64_t hash = Hash(bytes);
    for (const auto& sprite : sprites) {
        if (width != sprite.width || height != sprite.height || format != sprite.format || hash != sprite.hash)
            continue;
        if (rgba) result = Expand<4>(width, height, bytes);
        else result = Expand<4>(width, height, DecodeBlocks(sprite, bytes.data()));
        AddDialArt(result);
        return true;
    }
    return false;
}
}
