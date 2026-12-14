#include "hd_font.h"
#include "pc_prompts.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <utility>

namespace crackdown {
namespace {
using gpu::texturedumper::Image;
using gpu::texturedumper::Level;
constexpr size_t kBytes = 1024 * 2048;
constexpr uint64_t kLatin = 0x96C662C5A55A74DDull;
struct PromptSheet {
    uint64_t hash;
    struct Cap { int left, top, width; };
    std::array<Cap, kPromptWheel + 1> caps{};
};
std::atomic<std::shared_ptr<const PromptSheet>> prompts;

constexpr uint8_t png[] = {
#include "hd_font.inc"
};

uint64_t Hash(std::span<const uint8_t> bytes, uint64_t hash = 14695981039346656037ull) {
    for (uint8_t b : bytes) hash = (hash ^ b) * 1099511628211ull;
    return hash;
}

bool Original(uint32_t width, uint64_t hash) {
    // FNV-1a of every block, including transparent gutters and the unused rows.
    if (width == 1024) return hash == kLatin;
    return hash == 0xBCE2FF83907F0B3Aull || hash == 0xF2D17093A26700E7ull || hash == 0xEB6A68F0B6AEEAFCull;
}

void Size(Level& level, uint32_t w, uint32_t h) {
    level.pitch = w * 4;
    level.px.resize(size_t(level.pitch) * h);
}

void Decode(std::span<const uint8_t> blocks, Level& native) {
    // BC2 has explicit 4-bit alpha and always uses all four RGB565 colours.
    for (size_t i = 0; i < blocks.size(); i += 16) {
        const auto* block = blocks.data() + i;
        uint8_t colors[4][3];
        for (int j = 0; j < 2; ++j) {
            const unsigned rgb = block[8 + 2 * j] | (block[9 + 2 * j] << 8);
            const unsigned r = rgb >> 11, g = (rgb >> 5) & 63, b = rgb & 31;
            colors[j][0] = uint8_t((r << 3) | (r >> 2));
            colors[j][1] = uint8_t((g << 2) | (g >> 4));
            colors[j][2] = uint8_t((b << 3) | (b >> 2));
        }
        for (int c = 0; c < 3; ++c) {
            colors[2][c] = uint8_t((2 * colors[0][c] + colors[1][c] + 1) / 3);
            colors[3][c] = uint8_t((colors[0][c] + 2 * colors[1][c] + 1) / 3);
        }
        const size_t first = (i / native.pitch) * native.pitch * 4 + i % native.pitch;
        for (int y = 0; y < 4; ++y) {
            auto* dst = native.px.data() + first + y * native.pitch;
            for (int x = 0; x < 4; ++x) {
                const auto color = (block[12 + y] >> (2 * x)) & 3;
                std::memcpy(dst + 4 * x, colors[color], 3);
                dst[4 * x + 3] = uint8_t(((block[2 * y + x / 2] >> (4 * (x & 1))) & 15) * 17);
            }
        }
    }
}

// Treat each fractional texel as the area covered by a straight edge. A Sobel
// normal gives the direction. Invert the area of a square cut by that edge,
// then integrate it over each of the four half-size squares. This keeps stroke
// weight and the original footprint even for diagonal stems. Masks never mix.
void Split(const uint8_t* p, int stride, uint8_t* out, int pitch) {
    const int nw = p[-stride - 4], n = p[-stride], ne = p[-stride + 4];
    const int w = p[-4], e = p[4];
    const int sw = p[stride - 4], s = p[stride], se = p[stride + 4];
    const int low = std::min({nw, n, ne, w, e, sw, s, se});
    const int high = std::max({nw, n, ne, w, e, sw, s, se});
    if (*p <= low || *p >= high) return;
    const float dx = float(ne + 2 * e + se - nw - 2 * w - sw);
    const float dy = float(sw + 2 * s + se - nw - 2 * n - ne);
    const float a = std::max(std::abs(dx), std::abs(dy));
    const float b = std::min(std::abs(dx), std::abs(dy));
    if (!a) return;
    const float range = float(high - low), half = (a + b) * 0.5f;
    const float t = float(*p - low) / range;
    const float f = std::min(t, 1 - t);
    const float distance = 2 * a * f < b ? half - std::sqrt(2 * a * b * f) : a * (0.5f - f);
    const float center = t < 0.5f ? -2 * distance : 2 * distance;
    auto sample = [&](float d) {
        const float edge = std::max(0.0f, half - std::abs(d));
        const float area = edge >= b ? std::clamp(0.5f + d / a, 0.0f, 1.0f)
                                     : (d < 0 ? edge * edge / (2 * a * b) : 1 - edge * edge / (2 * a * b));
        return uint8_t(float(low) + area * range + 0.5f);
    };
    out[0] = sample(center - (dx + dy) * 0.5f);
    out[4] = sample(center + (dx - dy) * 0.5f);
    out[pitch] = sample(center - (dx - dy) * 0.5f);
    out[pitch + 4] = sample(center + (dx + dy) * 0.5f);
}

void Reconstruct(const Level& native, Level& large, uint32_t width, uint32_t height) {
    for (uint32_t y = 0; y < height; ++y) {
        const auto* p = native.px.data() + y * native.pitch;
        auto* dst = large.px.data() + 2 * y * large.pitch;
        for (uint32_t x = 0; x < width; ++x, p += 4, dst += 8) {
            std::memcpy(dst, p, 4);
            std::memcpy(dst + 4, p, 4);
            std::memcpy(dst + large.pitch, dst, 8);
            if (!x || !y || x + 1 == width || y + 1 == height) continue;
            for (int c = 0; c < 4; ++c)
                if (p[c] && p[c] != 255) Split(p + c, int(native.pitch), dst + c, int(large.pitch));
        }
    }
}

// The generated caps have binary alpha even at their two 45-degree cuts.
// Split each diagonal step between the two half-covered samples, carrying
// the rim colour into the new sample. Total alpha stays exact on each row.
void KeycapCorners(const Level& native, Level& large) {
    const int stride = int(native.pitch);
    for (unsigned y = 1025; y + 1 < 2048; ++y) {
        const auto* p = native.px.data() + y * native.pitch;
        auto* dst = large.px.data() + 2 * y * large.pitch;
        for (unsigned x = 0; x + 1 < 1024; ++x, p += 4, dst += 8) {
            if (std::abs(p[3] - p[7]) != 255 || p[3] != p[7 - stride] || p[7] != p[3 + stride]) continue;
            auto* left = dst + large.pitch + 4;
            auto* right = dst + 8;
            if (p[3])
                std::memcpy(right, left, 3);
            else
                std::memcpy(left, right, 3);
            left[3] = p[3] ? 128 : 127;
            right[3] = uint8_t(255 - left[3]);
        }
    }
}

// The left, middle and right sprites in font.png are the plate, lettering
// surface and mouse. Integrate each once at the actual HUD resolution.
using RGB = std::array<uint8_t, 3>;
struct Material {
    RGB plate[52][60]{};
    RGB ink[56]{};
    uint8_t mouse[40][32]{};
    bool ready = false;

    Material() {
        int w, h;
        auto src = rexglue_guide::image::Decode(png, sizeof(png), &w, &h);
        if (w != 2172 || h != 724 || src.size() != size_t(w) * h * 4) return;
        auto box = [&](int x, int y, int width, int height, RGB* color) {
            int sum[3]{}, a = 0;
            for (int j = y; j < y + height; ++j)
                for (int i = x; i < x + width; ++i) {
                    const auto* p = src.data() + (j * w + i) * 4;
                    a += p[3];
                    if (color) for (int c = 0; c < 3; ++c) sum[c] += p[c] * p[3];
                }
            if (a && color) for (int c = 0; c < 3; ++c) (*color)[c] = uint8_t((sum[c] + a / 2) / a);
            return uint8_t(a / (width * height));
        };
        for (int y = 0; y < 52; ++y)
            for (int x = 0; x < 60; ++x)
                box(136 + x * 507 / 60, 141 + y * 439 / 52, 9, 9, &plate[y][x]);
        for (int y = 0; y < 56; ++y)
            box(850, 184 + std::clamp(y - 8, 0, 40) * 9, 600, 6, &ink[y]);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 32; ++x)
                mouse[y][x] = box(1643 + 12 * x, 92 + 13 * y, 12, 13, nullptr);
        ready = true;
    }

    int MouseInk(int x, int y, unsigned key) const {
        // Light only the selected button inside the generated outline.
        if (y < 18 && (key == 1 || key == 2)) {
            int side = key == 1 ? x : 31 - x;
            int rim = 0;
            while (rim < 14 && mouse[y][rim] < 128) ++rim;
            if (side >= rim && side < 14 && (side < 12 || y < 6 || y >= 15))
                return side == rim ? mouse[y][x] : 255;
        }
        if ((key == 4 || key == kPromptWheel) && x >= 13 && x <= 18 && y >= 6 && y <= 14) return 255;
        if ((key == 5 || key == 6) && x < 7 && y >= 20 && y <= 27) return 255;
        return key == kPromptMouse ? mouse[y][x] : mouse[y][x] * 2 / 3;
    }
};

void Plate(Level& hd, const Level& native, const Material& art, PromptSheet::Cap cap, unsigned key) {
    const bool mouse = key == 1 || key == 2 || key == 4 || key == 5 || key == 6 ||
                       key == kPromptMouse || key == kPromptWheel;
    const int width = cap.width * 2 - 4;
    for (int y = 0; y < 52; ++y) {
        const auto* src = native.px.data() + (cap.top + 1 + y / 2) * native.pitch + 4 * (cap.left + 1);
        auto* p = hd.px.data() + (2 * cap.top + 2 + y) * hd.pitch + 8 * (cap.left + 1);
        for (int x = 0; x < width; ++x, p += 4) {
            if (!p[3]) continue;
            // Stretch the centre, keeping the two chamfers at a fixed size.
            int u = x < 16 ? x : x >= width - 16 ? 60 - (width - x) : 16 + (x - 16) * 28 / (width - 32);
            const auto& face = art.plate[y][u];
            const int i = 1 + x / 2, j = 1 + y / 2;
            int coverage = 0;
            if (mouse && x >= 14 && x < 46 && y >= 6 && y < 46) {
                coverage = art.MouseInk(x - 14, y - 6, key);
            } else if (std::min({i - 1, cap.width - 2 - i, j - 1, 26 - j, i + j - 8, cap.width + 19 - i - j}) >= 2) {
                // Recover the exact legend and arrow masks from Keycap::Write's
                // RGB565 endpoints. Every layout keeps its own word shapes.
                int dark = j < 8 ? 16 : j < 20 ? 8 : 0;
                int light = j < 4 || j >= 24 || i < 4 || i >= cap.width - 4 ? 132 : 239;
                if (src[4 * (x / 2)] > dark)
                    coverage = std::clamp((int(p[0]) - dark) * 255 / (light - dark), 0, 255);
            }
            for (int c = 0; c < 3; ++c)
                p[c] = uint8_t((face[c] * (255 - coverage) + art.ink[y + 2][c] * coverage + 127) / 255);
        }
    }
}

void Lettering(Level& hd, const Level& native, bool latin, const PromptSheet* sheet) {
    static const Material art;
    if (!art.ready) return;
    // All four XDK layouts use 28-row glyphs and a one-row gutter.
    // Skip the embedded pad art (including white symbols) in each packing.
    for (int y = 2; y < (latin ? 29 : 34) * 58; ++y) {
        const int row = (y - 2) / 58, line = (y - 2) % 58;
        if (line >= 56 || (latin && row == 3)) continue;
        const auto& ink = art.ink[line];
        auto* p = hd.px.data() + hd.pitch * y;
        for (unsigned x = 0; x < hd.pitch / 4; ++x, p += 4) {
            if (!p[3] || p[0] != 255 || p[1] != 255 || p[2] != 255) continue;
            const int u = x / 2;
            if (latin ? (row == 1 && u >= 130 && u < 158) || (row == 2 && u >= 643) ||
                        (row == 4 && u < 58)
                      : (row == 1 && u >= 618) || (row == 2 && u < 29)) continue;
            std::memcpy(p, ink.data(), 3);
        }
    }
    if (!sheet) return;
    for (unsigned key = 0; key <= kPromptWheel; ++key)
        if (sheet->caps[key].width) Plate(hd, native, art, sheet->caps[key], key);
}

void Reduce(const Level& src, Level& dst) {
    for (size_t y = 0; y < dst.px.size() / dst.pitch; ++y) {
        auto* row = dst.px.data() + y * dst.pitch;
        const auto* p = src.px.data() + 2 * y * src.pitch;
        for (size_t x = 0; x < dst.pitch; x += 4, p += 8)
            for (int c = 0; c < 4; ++c)
                row[x + c] = uint8_t((p[c] + p[c + 4] + p[src.pitch + c] + p[src.pitch + c + 4] + 2) / 4);
    }
}
} // namespace

void RegisterHdPromptFont(std::span<const uint8_t> bc2, std::span<const uint8_t> abc) {
    constexpr int count = 22 + 2 * (0xFFE5 + 1);
    if (bc2.size() != kBytes || abc.size() <= count + 4) return;
    const uint64_t top = Hash(bc2.first(kBytes / 2));
    if (top != 0x44364B0B9E1A74DDull) return;
    auto word = [&](int offset) { return abc[offset] * 256 + abc[offset + 1]; };
    if (word(20) != 0xFFE5 || word(count) || abc.size() != size_t(count + 4 + 16 * word(count + 2))) return;
    auto sheet = std::make_shared<PromptSheet>();
    int record = 1365;
    for (unsigned key = 0; key <= kPromptWheel; ++key) {
        if (key < kPromptMouse && !BindableKey(key)) continue;
        if (word(22 + 2 * (kPromptBase + key)) != record) return;
        const int offset = count + 4 + 16 * record++;
        if (size_t(offset + 16) > abc.size()) return;
        int x = word(offset), y = word(offset + 2), w = word(offset + 4) - x;
        if (w < 32 || w > 104 || x + w > 1024 || y < 1024 || y + 28 > 2048 ||
            (x | w) % 4 || y % 32 || word(offset + 6) != y + 28) return;
        sheet->caps[key] = {x, y, w};
    }
    if (record != word(count + 2)) return;
    sheet->hash = Hash(bc2.subspan(kBytes / 2), top);
    if (sheet->hash == kLatin) return;
    prompts.store(std::move(sheet));
}

bool HdFont(uint32_t width, uint32_t height, std::span<const uint8_t> bc2, Image& result) {
    if (!HdFontCandidate(width, height) || bc2.size() != kBytes) return false;
    const uint64_t hash = Hash(bc2);
    auto sheet = prompts.load();
    if (width != 1024 || !sheet || hash != sheet->hash) sheet.reset();
    if (!sheet && !Original(width, hash)) return false;
    try {
        Image out{DXGI_FORMAT_R8G8B8A8_UNORM, width * 2, height * 2};
        // UVs are normalized. The exact decoded sheet at level 1 and filtered
        // levels below it keep small text stable with the native mip sampler.
        auto& levels = out.levels;
        levels.resize(2);
        Size(levels[1], width, height);
        Decode(bc2, levels[1]);
        Size(levels[0], out.width, out.height);
        Reconstruct(levels[1], levels[0], width, height);
        if (sheet) KeycapCorners(levels[1], levels[0]);
        Lettering(levels[0], levels[1], width == 1024, sheet.get());
        while (width > 1 && height > 1) {
            width /= 2;
            height /= 2;
            Size(levels.emplace_back(), width, height);
            Reduce(levels[levels.size() - 2], levels.back());
        }
        result = std::move(out);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    }
}
} // namespace crackdown
