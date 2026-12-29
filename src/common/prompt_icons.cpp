#include "pc_prompts.h"
#include "hd_font.h"
#include "app/app.h"
#include "kernel/kernel.h"
#include <algorithm>
#include <fstream>

namespace crackdown {
namespace {
using Bytes = std::vector<uint8_t>;
constexpr int kWidth = 1024, kHeight = 2048, kCell = 28;
constexpr int kCount = 22 + 2 * (0xFFE5 + 1); // XDK v5, last translated character U+FFE5
constexpr auto kMetrics = "Crackdown_Font.abc", kTexture = "Crackdown_Font.dds";

// The HUD uses a linear BC2 atlas. Copy the game's own letter coverage into
// each keycap at its original size. The original alphabet and pad glyphs stay
// byte-identical. Each new icon occupies whole blocks including its gutter.
size_t Block(int x, int y) { return 128 + (y & ~3) * kWidth + (x & ~3) * 4; }

struct Keycap {
    int width;
    uint8_t ink[kCell][104]{};

    void Mouse(uint32_t key) {
        // Symmetric outline, split buttons, wheel and a lit button face.
        for (int y = 4; y <= 23; ++y) for (int x = 0; x < 16; ++x) {
            int inset = std::max(0, 3 - std::min(y - 4, 23 - y));
            int edge = std::min(x, 15 - x) - inset;
            if (edge < 0) continue;
            bool rim = edge == 0 || y == 4 || y == 23 || y == 12 || (y < 12 && (x == 7 || x == 8));
            bool active = (y < 12 && ((key == 1 && x < 7) || (key == 2 && x > 8))) ||
                          ((key == 4 || key == kPromptWheel) && x >= 6 && x <= 9 && y >= 6 && y <= 10) ||
                          ((key == 5 || key == 6) && x < 4 && y >= 13 && y <= 17);
            if (rim || active) ink[y][x + 8] = active || key == kPromptMouse ? 15 : 9;
        }
    }
    void Arrow(int x, int direction) {
        for (int d = -5; d <= 5; ++d) for (int s = -5; s <= 5; ++s) {
            if (std::abs(s) > 1 && (d < 0 || std::abs(d + std::abs(s) - 5) > 1)) continue;
            int forward = direction < 39 ? -d : d;
            if (direction & 1) ink[14+s][x+forward] = 15;
            else ink[14+forward][x+s] = 15;
        }
    }
    void Write(Bytes& dds, int left, int top) const {
        for (int by = 0; by < kCell; by += 4) for (int bx = 0; bx < width; bx += 4) {
            auto* block = dds.data() + Block(left + bx, top + by);
            // RGB565 endpoints: ice white on deep cobalt, cyan at the rim.
            const uint16_t high = (by == 0 || by == 24 || bx == 0 || bx+4 == width) ? 0x86FF : 0xEFBF;
            const uint16_t low = by < 8 ? 0x11F2 : by < 20 ? 0x08EB : 0x0068;
            std::memcpy(block + 8, &high, 2);
            std::memcpy(block + 10, &low, 2);
            for (int j = 0; j < 4; ++j) {
                unsigned alpha = 0, colors = 0;
                for (int i = 0; i < 4; ++i) {
                    const int x = bx+i, y = by+j;
                    const int edge = std::min({x-1, width-2-x, y-1, 26-y, x+y-8, width+19-x-y});
                    const auto coverage = ink[y][x];
                    const int color = edge == 0 ? 0 : edge == 1 ? 3 :
                        coverage >= 13 ? 0 : coverage >= 8 ? 2 : coverage >= 3 ? 3 : 1;
                    if (edge >= 0) alpha |= 15u << (4*i);
                    colors |= color << (2*i);
                }
                block[2*j] = uint8_t(alpha);
                block[2*j+1] = uint8_t(alpha >> 8);
                block[12+j] = uint8_t(colors);
            }
        }
    }
};

bool AddIcons(Bytes& abc, Bytes& dds) {
    // These hashes pin the translator, record size, texture format, and the
    // unused lower half of the atlas. Never reinterpret a mod or another font.
    if (app::Sha1(abc) != "9a3ea028191c074bb1ddda3ffad24097dc66a3b2" ||
        app::Sha1(dds) != "34cf0794c0012d2ae10ce6e2bee6327f52513e18") return false;
    abc.reserve(abc.size() + 16*(kPromptWheel+1));
    auto glyph = [&](char c) {
        return abc.data() + kCount + 4 + 16*ppc_ld16(abc.data()+22+2*uint8_t(c));
    };
    auto measure = [&](const std::string& label) {
        int advance = 0;
        for (char c : label) advance += ppc_ld16(glyph(c)+12);
        return advance;
    };
    uint32_t count = ppc_ld32(abc.data()+kCount);
    int left = 0, top = 1024;
    for (uint32_t key = 0; key <= kPromptWheel; ++key) {
        if (key < kPromptMouse && !BindableKey(key)) continue;
        const bool mouse = key == 1 || key == 2 || key == 4 || key == 5 || key == 6 || key == kPromptMouse || key == kPromptWheel;
        const bool arrow = key >= 37 && key <= 40;
        auto label = key == kPromptWasd ? "WASD" : key == kPromptArrows || arrow ? "" :
                     mouse ? key == 5 ? "4" : key == 6 ? "5" : "" : KeycapName(key);
        if (measure(label) > 88) label = "Key " + std::to_string(key);
        int advance = measure(label);
        int width = key == kPromptArrows ? 68 : key == kPromptWheel ? 44 : std::max(32, (advance + (mouse ? 35 : 19)) & ~3);
        if (left + width > kWidth) { left = 0; top += 32; }
        if (width > 104 || top + kCell > kHeight) return false;
        Keycap cap{width};
        if (mouse) cap.Mouse(key);
        if (key == kPromptWheel) {
            for (int i = 0; i < 5; ++i) for (int x = -i; x <= i; ++x)
                cap.ink[6+i][32+x] = cap.ink[21-i][32+x] = 15;
        }
        if (arrow) cap.Arrow(16, key);
        if (key == kPromptArrows) for (int i = 0; i < 4; ++i) cap.Arrow(13+14*i, 37+i);
        int pen = mouse ? 26 : (width-advance)/2;
        for (char c : label) {
            const auto* g = glyph(c);
            const int x0 = ppc_ld16(g), y0 = ppc_ld16(g+2), offset = int16_t(ppc_ld16(g+8));
            for (int y = 0; y < kCell; ++y) for (int x = x0; x < ppc_ld16(g+4); ++x) {
                const int dest = pen+offset+x-x0;
                if (dest < 0 || dest >= width) return false;
                auto pair = dds[Block(x, y0+y) + 2*((y0+y)&3) + ((x&3)>>1)];
                auto& ink = cap.ink[y][dest];
                ink = std::max(ink, uint8_t((pair >> (4*(x&1))) & 15));
            }
            pen += ppc_ld16(g+12);
        }
        cap.Write(dds, left, top);
        ppc_st16(abc.data()+22+2*(kPromptBase+key), uint16_t(count++));
        for (int value : {left, top, left+width, top+kCell, 0, width, width+1, 0}) {
            abc.push_back(uint8_t(value >> 8));
            abc.push_back(uint8_t(value));
        }
        left += width;
    }
    ppc_st32(abc.data()+kCount, count);
    return true;
}

bool Store(const std::filesystem::path& path, const Bytes& bytes) {
    std::ifstream cached(path, std::ios::binary | std::ios::ate);
    if (cached && cached.tellg() == std::streamoff(bytes.size())) {
        Bytes prior(bytes.size());
        cached.seekg(0);
        if (cached.read(reinterpret_cast<char*>(prior.data()), prior.size()) && prior == bytes) return true;
    }
    cached.close();
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out.close();
    return bool(out);
}

bool MountIcons() {
    if (app::BootLanguage() != app::kEnglish) return false;
    Bytes abc, dds;
    const std::string root = "game:/Local/en-US/";
    if (!kernel::ReadGameFile(root+kMetrics, abc, 152886) ||
        !kernel::ReadGameFile(root+kTexture, dds, 2097280) || !AddIcons(abc, dds)) return false;
    namespace fs = std::filesystem;
    const auto folder = app::StorageDir() / "prompt-font";
    fs::create_directories(folder);
    if (fs::is_symlink(folder)) return false;
    for (const auto& entry : fs::directory_iterator(folder)) {
        auto name = entry.path().filename();
        if ((name != kMetrics && name != kTexture) || entry.is_symlink() ||
            !entry.is_regular_file() || entry.hard_link_count() != 1) return false;
    }
    if (!Store(folder/kMetrics, abc) || !Store(folder/kTexture, dds)) return false;
    kernel::MountDiscOverlay("Local/en-US", folder.string());
    RegisterHdPromptFont(std::span<const uint8_t>(dds).subspan(128), abc);
    return true;
}
} // namespace

void InitializePromptIcons() {
    try {
        if (MountIcons()) {
            pc_prompt_images.store(true, std::memory_order_release);
            LOGR("Crackdown PC prompts: mounted native HUD keycap and mouse images");
            return;
        }
    } catch (const std::exception& error) {
        LOGE("Crackdown prompt font unavailable (%s)", error.what());
    }
    LOGR("Crackdown PC prompts: retaining text fallback");
}
} // namespace crackdown
