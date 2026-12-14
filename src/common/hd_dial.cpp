#include "hd_dial.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"

#include <algorithm>
#include <span>
#include <utility>

namespace crackdown {
namespace {
using gpu::texturedumper::Image;
using gpu::texturedumper::Level;

constexpr uint8_t compass[] = {
#include "hd_compass.inc"
};
constexpr uint8_t reticle[] = {
#include "hd_reticle.inc"
};

// Both guest shaders tint a single coverage channel. Decode the white
// artwork once, retaining its translucent edge and interior shading.
Level Decode(std::span<const uint8_t> png, int width, int height) {
    int w, h;
    auto rgba = rexglue_guide::image::Decode(png.data(), png.size(), &w, &h);
    if (w != width || h != height || rgba.size() != size_t(w) * h * 4) return {};
    Level mask;
    mask.pitch = unsigned(w);
    mask.px.resize(size_t(w) * h);
    for (size_t i = 0; i < mask.px.size(); ++i)
        mask.px[i] = uint8_t((rgba[i * 4] * rgba[i * 4 + 3] + 127) / 255);
    return mask;
}

struct Rect {
    unsigned x, y, w, h;
};

// Destination coordinates are in the original sheet's texels. Clamping
// within each source rectangle prevents filtering adjacent atlas entries.
void Place(Level& dst, unsigned scale, Rect to, const Level& src, Rect from, bool rgba = false) {
    const unsigned channels = rgba ? 4 : 1;
    const unsigned w = to.w * scale, h = to.h * scale;
    for (unsigned y = 0; y < h; ++y) {
        const float v = std::clamp((y + 0.5f) * from.h / h - 0.5f, 0.f, float(from.h - 1));
        const auto* a = src.px.data() + (from.y + unsigned(v)) * src.pitch + from.x;
        const auto* b = unsigned(v) + 1 < from.h ? a + src.pitch : a;
        const float fy = v - unsigned(v);
        auto* out = dst.px.data() + (to.y * scale + y) * dst.pitch + to.x * scale * channels;
        for (unsigned x = 0; x < w; ++x, out += channels) {
            const float u = std::clamp((x + 0.5f) * from.w / w - 0.5f, 0.f, float(from.w - 1));
            const unsigned i = unsigned(u), j = std::min(i + 1, from.w - 1);
            const float fx = u - i;
            const float top = a[i] + fx * (a[j] - a[i]), bottom = b[i] + fx * (b[j] - b[i]);
            out[0] = uint8_t(top + fy * (bottom - top) + 0.5f);
            if (rgba) {
                out[1] = out[2] = out[0];
                out[3] = 255;
            }
        }
    }
}

void Compass(Level& dst, const Level& native, const Level& art) {
    // The guest rotates page 0 with the filled shadows on page 5, while
    // the two rims on page 2 stay fixed. Keep the original cone and discs.
    for (unsigned page : {1u, 3u, 4u, 5u})
        Place(dst, 4, {0, 256 * page, 256, 256}, native, {0, 512 * page, 512, 512});
    Place(dst, 4, {112, 6, 32, 26}, art, {549, 29, 156, 130});
    Place(dst, 4, {17, 117, 15, 19}, art, {75, 582, 75, 88});
    Place(dst, 4, {224, 117, 15, 19}, art, {1104, 582, 76, 88});
    Place(dst, 4, {119, 224, 19, 15}, art, {582, 1094, 90, 77});
    Place(dst, 4, {26, 512 + 26, 204, 204}, art, {160, 164, 918, 914});
}

void Reticle(Level& dst, unsigned scale, unsigned width, const Level& art) {
    // The title bends each strip into six independently animated sectors.
    // Fit the tick separately so its centre and both arm lengths stay fixed.
    if (width == 180) {
        Place(dst, scale, {1, 20, 82, 10}, art, {20, 125, 1036, 88});
        Place(dst, scale, {85, 2, 10, 28}, art, {1057, 45, 58, 168});
        Place(dst, scale, {97, 20, 82, 10}, art, {1116, 125, 1036, 88});
    } else if (width == 68) {
        Place(dst, scale, {0, 0, 32, 12}, art, {36, 345, 1034, 96}, true);
        Place(dst, scale, {32, 0, 4, 12}, art, {1070, 345, 32, 96}, true);
        Place(dst, scale, {36, 0, 32, 12}, art, {1102, 345, 1034, 96}, true);
    } else {
        Place(dst, scale, {0, 0, 7, 7}, art, {1043, 578, 86, 89});
    }
}
}

void AddDialArt(Image& image) {
    const unsigned w = image.width / 2, h = image.height / 2;
    const bool map = w == 256 && h == 1536, ring = w == 68 && h == 12;
    if (!map && !ring && !(w == 180 && h == 32) && !(w == 7 && h == 7)) return;
    if (image.format != (ring ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R8_UNORM)) return;
    const Level* art;
    if (map) {
        static const Level sheet = Decode(compass, 1254, 1254);
        art = &sheet;
    } else {
        static const Level sheet = Decode(reticle, 2172, 724);
        art = &sheet;
    }
    if (art->px.empty()) return;
    for (unsigned scale = 4; scale <= (map ? 4u : 8u); scale *= 2) {
        Level level;
        level.pitch = scale * w * (ring ? 4 : 1);
        level.px.resize(level.pitch * scale * h);
        if (map) Compass(level, image.levels.front(), *art);
        else Reticle(level, scale, w, *art);
        image.levels.insert(image.levels.begin(), std::move(level));
        image.width = scale * w;
        image.height = scale * h;
    }
}
}
