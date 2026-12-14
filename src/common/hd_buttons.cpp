#include "hd_buttons.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"

#include <algorithm>
#include <cstring>

namespace crackdown {
namespace {
using gpu::texturedumper::Image;

constexpr uint8_t button[] = {
#include "hd_button.inc"
};
constexpr uint8_t disabled[] = {
#include "hd_disabled.inc"
};

// FNV-1a over all 183 x 53 texels, including the transparent RGB. Frame 1749
// maps BGRA through the original fetch swizzle. Match the PNG decoder's
// other channel order and alpha conversions only for the same two assets.
enum class Alpha { Straight, BlackAtZero, Floor, Nearest };
struct Signature {
    uint64_t bgra, rgba;
    bool disabled;
    Alpha alpha;
};
constexpr Signature signatures[] = {
    {0x9DDD1054A8BAC1DA, 0x5ACAA6052F3C9796, false, Alpha::Straight},
    {0x6FD532FCF7D1983F, 0xEE362D524D963697, true,  Alpha::Straight},
    // Some decoders zero RGB at alpha zero.
    {0xC2891FE8E8B2A43B, 0xE70D24A06561E07F, false, Alpha::BlackAtZero},
    {0x1FE2542F7FF2BEE1, 0xF45C971F9EFDF749, true,  Alpha::BlackAtZero},
    {0x2018FBE3F80709DD, 0xB0C9871A5B35C075, false, Alpha::Floor},
    {0x68FC4F9BC19ECBE9, 0xBA7C1FB7DB4F7089, true,  Alpha::Floor},
    {0x6F12AFB00133B992, 0x81D2CFF0D3892FE6, false, Alpha::Nearest},
    {0x959B3C4F3AB85113, 0x29751D7403AB20FF, true,  Alpha::Nearest},
};

Image Decode(std::span<const uint8_t> png, unsigned x, unsigned y, unsigned w, unsigned h) {
    int width, height;
    auto pixels = rexglue_guide::image::Decode(png.data(), png.size(), &width, &height);
    if (width != 2172 || height != 724 || pixels.size() != size_t(width) * height * 4 ||
        x + w > unsigned(width) || y + h > unsigned(height)) return {};

    // The native 157 x 27 face has a 13-texel transparent margin on all
    // sides. Keep the original normalized UVs and let the GPU filter the
    // generated pixels directly, without resampling the border on the CPU.
    const unsigned left = (13 * w + 78) / 157, top = (13 * h + 13) / 27;
    Image out{DXGI_FORMAT_R8G8B8A8_UNORM, w + left * 2, h + top * 2};
    auto& level = out.levels.emplace_back();
    level.pitch = out.width * 4;
    level.px.resize(level.pitch * out.height);
    for (unsigned row = 0; row < h; ++row) {
        auto* dst = level.px.data() + (top + row) * level.pitch + left * 4;
        const auto* src = pixels.data() + ((y + row) * width + x) * 4;
        std::memcpy(dst, src, w * 4);
        for (unsigned i = 0; i < w * 4; i += 4) std::swap(dst[i], dst[i + 2]);
    }
    return out;
}

const Image& Face(bool dimmed) {
    if (dimmed) {
        static const Image image = Decode(disabled, 153, 210, 1866, 303);
        return image;
    }
    static const Image image = Decode(button, 110, 213, 1950, 286);
    return image;
}
}

void WarmHdButtons() {
    Face(false);
    Face(true);
}

bool HdButton(uint32_t width, uint32_t height, std::span<const uint8_t> rgba, Image& result) {
    if (width != 183 || height != 53 || rgba.size() != 183 * 53 * 4) return false;
    uint64_t hash = 14695981039346656037ull;
    for (uint8_t byte : rgba) hash = (hash ^ byte) * 1099511628211ull;
    for (const auto& sig : signatures) {
        if (hash != sig.bgra && hash != sig.rgba) continue;
        const auto& face = Face(sig.disabled);
        if (face.levels.empty()) return false;
        result = face;
        if (hash == sig.bgra && sig.alpha == Alpha::Straight) return true;
        auto& pixels = result.levels[0].px;
        for (size_t i = 0; i < pixels.size(); i += 4) {
            if (hash == sig.rgba) std::swap(pixels[i], pixels[i + 2]);
            if (sig.alpha == Alpha::BlackAtZero) {
                if (!pixels[i + 3]) pixels[i] = pixels[i + 1] = pixels[i + 2] = 0;
            } else if (sig.alpha != Alpha::Straight) {
                const int bias = sig.alpha == Alpha::Nearest ? 127 : 0;
                for (size_t j = i; j < i + 3; ++j)
                    pixels[j] = uint8_t((pixels[j] * pixels[i + 3] + bias) / 255);
            }
        }
        return true;
    }
    return false;
}
}
