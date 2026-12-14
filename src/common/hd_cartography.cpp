#include "hd_cartography.h"
#include "gpu/texturedumper.h"
#include "../../third_party/rexliveless/src/image.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>
#include <vector>

namespace crackdown {
namespace {
constexpr uint8_t atlas[] = {
#include "hd_cartography.inc"
};
constexpr uint8_t agency[] = {
#include "hd_agency.inc"
};

using Color = std::array<uint8_t, 3>;
constexpr unsigned side = 2048;

// Only map_world uses this path. The validated BC1 payload has no
// transparent texels. Decode the colors in the same order as the SRV.
std::vector<Color> DecodeMap(const uint8_t* block) {
    std::vector<Color> map(side * side);
    for (unsigned y = 0; y < side; y += 4) {
        for (unsigned x = 0; x < side; x += 4, block += 8) {
            const int a = block[0] | block[1] << 8, b = block[2] | block[3] << 8;
            Color colors[4]{};
            for (int j = 0; j < 3; ++j) {
                const int shift = j == 0 ? 11 : j == 1 ? 5 : 0;
                const int mask = j == 1 ? 63 : 31;
                auto expand = [mask, shift](int v) { return (((v >> shift) & mask) * 255 + mask/2) / mask; };
                int u = expand(a), v = expand(b);
                colors[0][j] = u;
                colors[1][j] = v;
                colors[2][j] = a > b ? (2*u + v + 1)/3 : (u + v)/2;
                colors[3][j] = (u + 2*v + 1)/3;
            }
            for (unsigned j = 0; j < 4; ++j) for (unsigned i = 0; i < 4; ++i)
                map[(y+j)*side+x+i] = colors[(block[4+j] >> (2*i)) & 3];
        }
    }
    return map;
}

// These are fill choices, never a second map. Each source cell always owns
// its original 2x2 footprint, including one-cell alleys, ramps and piers.
enum Material { Water, Roof, Pavement, Park, Beach, Rock };
Material Fill(Color c) {
    const auto [r,g,b] = c;
    if (g-r > 28 && b-g > 20) return Water;
    if (g > std::max(r,b) + 8) return Park;
    if (r-b > 12 && g-b > 6) return Beach;
    if (b-r > 17 || b-g > 16) return Roof;
    if (r >= 112 && std::max({r,g,b}) - std::min({r,g,b}) <= 9) return Pavement;
    return Rock;
}

int Difference(Color a, Color b) {
    return std::max({std::abs(a[0]-b[0]), std::abs(a[1]-b[1]), std::abs(a[2]-b[2])});
}

// Registered against the original map's coast and tower. Coordinates are
// output texel centers in the 2048-square source frame. Never let artwork
// paint over native water or cut the original southwest pier out of land.
void AgencyDetail(const uint8_t* art, unsigned x, unsigned y, Color native, Color& out) {
    constexpr int width = 1366, height = 1152;
    const double px = ((x + 0.5)*0.5 - 945.8719) / 0.1809924 - 0.5;
    const double py = ((y + 0.5)*0.5 - 877.3734) / 0.1830452 - 0.5;
    const int u = int(px), v = int(py);
    if (u < 1 || v < 1 || u >= width-2 || v >= height-2) return;
    const auto p = art + 4*(v*width+u);
    if (p[0] < 16 && p[1] > 28 && p[2] > p[1]+26) return;

    // One output texel covers about 2.75 painted pixels. Integrate a tent
    // around its fractional center to avoid stair steps as the map rotates.
    const double fx = px-u, fy = py-v;
    const double wx[4] = {1-fx,2-fx,1+fx,fx}, wy[4] = {1-fy,2-fy,1+fy,fy};
    int color[3]{};
    for (int k = 0; k < 3; ++k) {
        double sum = 0;
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i)
            sum += wx[i]*wy[j]*p[4*((j-1)*width+i-1)+k];
        color[k] = int(sum/16 + 0.5);
    }
    // The district map represents the dark courtyards in green. Keep the
    // original terrain in those areas. Require native support for a light
    // pavement fill, so the print cannot open a new route across a shadow.
    if (color[1] > std::max(color[0],color[2])+22) return;
    const int lift = std::clamp((native[0]-54)*2, 0, 50);
    for (int k = 0; k < 3; ++k) {
        const int delta = std::clamp((color[k]-native[k])*4/5, -50, lift);
        out[k] = uint8_t(native[k]+delta);
    }
}

// One opaque BC7 mode 6 block. Each 4x4 output block lies wholly inside
// one original BC1 palette. Pick the widest color axis and project onto
// its endpoints. The two odd endpoint bits keep alpha exactly 255.
void Pack(const Color (&pixels)[16], uint8_t* dst) {
    int lo = 0, hi = 0, span = -1;
    for (int k = 0; k < 3; ++k) {
        int a = 0, b = 0;
        for (int i = 1; i < 16; ++i) {
            if (pixels[i][k] < pixels[a][k]) a = i;
            if (pixels[i][k] > pixels[b][k]) b = i;
        }
        const int range = pixels[b][k] - pixels[a][k];
        if (range > span) lo = a, hi = b, span = range;
    }
    int axis[3];
    int norm = 0;
    for (int k = 0; k < 3; ++k) {
        axis[k] = pixels[hi][k] - pixels[lo][k];
        norm += axis[k] * axis[k];
    }
    uint64_t indices = 0;
    if (norm) {
        for (int i = 0; i < 16; ++i) {
            int dot = 0;
            for (int k = 0; k < 3; ++k) dot += axis[k] * (pixels[i][k] - pixels[lo][k]);
            indices |= uint64_t(std::clamp((dot * 15 + norm/2) / norm, 0, 15)) << (i*4);
        }
    }
    if (indices & 8) { // index zero has only three bits
        std::swap(lo, hi);
        indices = ~indices;
    }
    indices = (indices & ~uint64_t(15)) | ((indices & 7) << 1) | 1;
    uint64_t endpoints = 0x40 | (uint64_t(0x7FFF) << 49);
    for (int k = 0; k < 3; ++k) {
        endpoints |= uint64_t(pixels[lo][k] >> 1) << (7 + 14*k);
        endpoints |= uint64_t(pixels[hi][k] >> 1) << (14 + 14*k);
    }
    for (int j = 0; j < 8; ++j) {
        dst[j] = uint8_t(endpoints >> (8*j));
        dst[j+8] = uint8_t(indices >> (8*j));
    }
}
}

bool HdCartography(uint32_t width, uint32_t height, std::span<const uint8_t> bc1,
                   gpu::texturedumper::Image& result) {
    if (width != side || height != side || bc1.size() != side * side / 2) return false;
    uint64_t hash = 14695981039346656037ull;
    for (uint8_t byte : bc1) hash = (hash ^ byte) * 1099511628211ull;
    if (hash != 0x12DE77AE8638227Full) return false;

    int w, h;
    auto art = rexglue_guide::image::Decode(atlas, sizeof(atlas), &w, &h);
    if (w != 1536 || h != 1024 || art.size() != size_t(w)*h*4) return false;
    int aw, ah;
    auto island = rexglue_guide::image::Decode(agency, sizeof(agency), &aw, &ah);
    if (aw != 1366 || ah != 1152 || island.size() != size_t(aw)*ah*4) return false;
    // Mirror the interior of each painted panel to keep seams and the
    // sheet's separators out of the image. Preserve the source palette
    // by transferring the RGB variation relative to each panel's mean.
    constexpr int tile = 504;
    auto mirror = [](int pos) {
        int n = pos % (tile * 2);
        return 4 + std::min(n, tile * 2 - 1 - n);
    };
    auto ink = [&](int m, int x, int y) {
        return art.data() + ((m/3*512 + mirror(y))*w + m%3*512 + mirror(x))*4;
    };
    int mean[6][3]{};
    for (int m = 0; m < 6; ++m) {
        for (int y = 0; y < tile; ++y) for (int x = 0; x < tile; ++x) {
            const auto p = ink(m,x,y);
            for (int k = 0; k < 3; ++k) mean[m][k] += p[k];
        }
        for (int& v : mean[m]) v = (v + tile*tile/2) / (tile*tile);
    }
    const auto map = DecodeMap(bc1.data());
    gpu::texturedumper::Image image{DXGI_FORMAT_BC7_UNORM, side*2, side*2};
    auto& level = image.levels.emplace_back();
    level.pitch = image.width/4 * 16;
    level.px.resize(level.pitch * (image.height/4));
    auto dst = level.px.data();
    for (unsigned y = 0; y < side; y += 2) for (unsigned x = 0; x < side; x += 2) {
        Color block[16];
        for (unsigned j = 0; j < 2; ++j) for (unsigned i = 0; i < 2; ++i) {
            const unsigned pos = (y+j)*side + x+i;
            const auto c = map[pos];
            const Material m = Fill(c);
            const Color horizontal[] = {map[pos-(x+i > 0)], map[pos+(x+i+1 < side)]};
            const Color vertical[] = {map[pos-side*(y+j > 0)], map[pos+side*(y+j+1 < side)]};
            const int contrast = std::min(Difference(horizontal[0],horizontal[1]),
                                          Difference(vertical[0],vertical[1]));
            // Raise the pavement and ink the existing roof and curb edges.
            // Suppress small BC1 quantization steps and leave the sea alone.
            int accent[3]{};
            if (m != Water) for (int k = 0; k < 3; ++k) {
                const int diff = 4*c[k] - horizontal[0][k] - horizontal[1][k] - vertical[0][k] - vertical[1][k];
                const int line = std::min(8, std::max(0, std::abs(diff)-12)/4);
                accent[k] = std::clamp((c[k]-92)/3, -15, 20) + (diff > 0 ? line : -line)
                            + (m == Pavement ? 12 : 0);
            }
            for (unsigned v = 0; v < 2; ++v) for (unsigned u = 0; u < 2; ++u) {
                const auto p = ink(m, 2*(x+i)+u, 2*(y+j)+v);
                Color& out = block[4*(2*j+v) + 2*i+u];
                const Color a = horizontal[u], b = vertical[v];
                // Two matching neighbors across a corner support a diagonal
                // only if the opposite neighbors differ. Isolated lines and
                // dots keep their centers. The owning cell always has >50%.
                const int diagonal = std::max(0, contrast - Difference(a,b));
                const int weight = 20 + (42*diagonal)/(contrast+1);
                for (int k = 0; k < 3; ++k) {
                    const int edge = (a[k]+b[k]-2*c[k])*weight/256;
                    const int grain = p[k] - mean[m][k];
                    const int detail = m == Water ? std::clamp(grain, -32, 40)
                                                  : std::clamp(grain*2/3, -20, 24);
                    out[k] = uint8_t(std::clamp(c[k] + edge + std::clamp(detail+accent[k], -44, 46), 0, 255));
                }
                if (m != Water && x+i >= 960 && x+i < 1175 && y+j >= 875 && y+j < 1090)
                    AgencyDetail(island.data(), 2*(x+i)+u, 2*(y+j)+v, c, out);
            }
        }
        Pack(block, dst);
        dst += 16;
    }
    result = std::move(image);
    return true;
}
}
