#include "hd_xui.h"
#include "hd_buttons.h"
#include "hd_finish.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace crackdown {
namespace {
struct Sprite {
    uint32_t w, h;
    uint64_t hash;
    Face face;
    auto size() const { return std::pair{w,h}; }
};
constexpr Sprite sprites[] = {
#include "../../resources/hd-ui/xui_keys.inc"
};
auto First(uint32_t w, uint32_t h) {
    return std::lower_bound(std::begin(sprites), std::end(sprites), std::pair{w,h},
        [](const Sprite& s, auto size) { return s.size() < size; });
}

constexpr uint8_t focus[] = {
#include "hd_focus.inc"
};
constexpr uint8_t tab[] = {
#include "hd_tab.inc"
};
using Pixel = std::array<float,4>;
using gpu::texturedumper::Image;
using gpu::texturedumper::Level;

struct Tap {
    int at[4];
    float weight[4];
};
std::vector<Tap> Axis(int length, int scale) {
    std::vector<Tap> taps(length * scale);
    for (int i=0; i<length*scale; ++i) {
        const float pos = (i+0.5f)/scale - 0.5f;
        const int p = int(std::floor(pos));
        const float f = pos-p, g = 1-f;
        auto& t = taps[i];
        for (int j=0; j<4; ++j) t.at[j] = std::clamp(p+j-1,0,length-1);
        t.weight[0] = -0.5f*f*g*g;
        t.weight[1] = 1-f*f*(2.5f-1.5f*f);
        t.weight[2] = 1-g*g*(2.5f-1.5f*g);
        t.weight[3] = -0.5f*g*f*f;
    }
    return taps;
}
uint8_t Byte(float x) { return uint8_t(std::clamp(x+0.5f,0.f,255.f)); }

// Reconstruct in premultiplied coverage, then return straight alpha to XUI.
// Four horizontal scanlines are enough regardless of the map's height.
Level Scale(std::span<const uint8_t> pixels, int w, int h, int scale) {
    const auto cols = Axis(w,scale), rows = Axis(h,scale);
    Level out;
    out.pitch = w*scale*4;
    out.px.resize(out.pitch*rows.size());
    std::array<std::vector<Pixel>,4> lines;
    int loaded = -1;
    for (size_t y=0; y<rows.size(); ++y) {
        const auto& v = rows[y];
        while (loaded < v.at[3]) {
            auto& line = lines[++loaded & 3];
            line.resize(cols.size());
            const auto* row = pixels.data() + size_t(loaded)*w*4;
            for (size_t x=0; x<cols.size(); ++x) {
                Pixel sum{};
                const auto& u = cols[x];
                for (int j=0; j<4; ++j) {
                    const auto* p = row + 4*u.at[j];
                    const float a = u.weight[j]*p[3];
                    for (int c=0; c<3; ++c) sum[c] += a*p[c];
                    sum[3] += a;
                }
                line[x] = sum;
            }
        }
        auto* dst = out.px.data()+y*out.pitch;
        for (size_t x=0; x<cols.size(); ++x, dst+=4) {
            Pixel sum{};
            for (int j=0; j<4; ++j) {
                const auto& p = lines[v.at[j]&3][x];
                for (int c=0; c<4; ++c) sum[c] += p[c]*v.weight[j];
            }
            dst[3] = Byte(sum[3]);
            if (dst[3]) for (int c=0; c<3; ++c) dst[c] = Byte(sum[c]/sum[3]);
        }
    }
    return out;
}

struct Material {
    std::vector<uint8_t> rgba;
    explicit Material(std::span<const uint8_t> png) {
        int w, h;
        rgba = rexglue_guide::image::Decode(png.data(),png.size(),&w,&h);
        if (w!=2172 || h!=724 || rgba.size()!=2172*724*4) rgba.clear();
    }
};
const Material& Art(bool selected) {
    if (selected) { static const Material m(focus); return m; }
    static const Material m(tab);
    return m;
}

// Keep the title's animated glow, opacity, and angled tab silhouettes.
// The new gloss is mapped into the actual visible face, excluding padding.
void ApplyMaterial(Face face, Level& image, int scale, bool rgba) {
    const bool selected = face==Face::Focus;
    const auto& art = Art(selected).rgba;
    if (art.empty()) return;
    for (unsigned y=0; y<image.px.size()/image.pitch; ++y) {
        const float v = ((y+0.5f)/scale-13)/27;
        if (v<0 || v>=1) continue;
        const float left = selected ? 13 : face==Face::Middle ? 26 : face==Face::Left ? 11+25*v : 11;
        const float right = selected ? 170 : face==Face::Middle ? 180 : face==Face::Right ? 194-25*v : 194;
        for (unsigned x=0; x<image.pitch/4; ++x) {
            const float u = ((x+0.5f)/scale-left)/(right-left);
            if (u<0 || u>=1) continue;
            auto* p = image.px.data()+y*image.pitch+4*x;
            if (!p[3]) continue;
            const int sx = selected ? 153+int(1847*u) : 274+int(1624*u);
            const int sy = selected ? 197+int(295*v) : 228+int(265*v);
            const auto* gloss = art.data()+4*(sy*2172+sx);
            // The title tints the tab and adds a separate focus layer.
            // Preserve the brilliant native accent on the diagonal edges.
            const float blend = (selected ? 0.86f : p[3]>185 ? 0.23f : 0.53f)*gloss[3]/255.f;
            for (int c=0; c<3; ++c) p[c] = Byte(p[c]+blend*(gloss[rgba ? c : 2-c]-p[c]));
        }
    }
}
}

bool HdXuiCandidate(uint32_t w, uint32_t h) {
    auto it = First(w,h);
    return it!=std::end(sprites) && it->w==w && it->h==h;
}
bool HdXui(uint32_t w, uint32_t h, std::span<const uint8_t> pixels, Image& out) {
    if (!HdXuiCandidate(w,h) || pixels.size()!=size_t(w)*h*4) return false;
    if (w==183 && h==53 && HdButton(w,h,pixels,out)) return true;
    for (bool rgba : {false,true}) {
        const auto hash = XuiHash(pixels,rgba);
        for (auto it=First(w,h); it!=std::end(sprites) && it->w==w && it->h==h; ++it) {
            if (it->hash!=hash) continue;
            const int scale = w*h<=65536 && std::max(w,h)<=1024 ? 4 : 2;
            Image result{DXGI_FORMAT_R8G8B8A8_UNORM,w*scale,h*scale};
            for (int factor=scale; factor>1; factor/=2) {
                auto& level = result.levels.emplace_back(Scale(pixels,w,h,factor));
                if (it->face==Face::Focus || it->face==Face::Left || it->face==Face::Middle || it->face==Face::Right)
                    ApplyMaterial(it->face,level,factor,rgba);
                else
                    PaintInterface(it->face,level,rgba);
            }
            result.levels.push_back({{pixels.begin(),pixels.end()},w*4});
            out = std::move(result);
            return true;
        }
    }
    return false;
}
}
