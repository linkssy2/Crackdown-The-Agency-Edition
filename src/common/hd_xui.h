#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace gpu::texturedumper { struct Image; }
namespace crackdown {
bool HdXuiCandidate(uint32_t w, uint32_t h);
bool HdXui(uint32_t w, uint32_t h, std::span<const uint8_t> pixels, gpu::texturedumper::Image& out);

// FNV-1a over level 0 in the title's native BGRA memory order. The original
// fetch swizzle is applied by the GPU after the HD image is bound.
inline uint64_t XuiHash(std::span<const uint8_t> bytes, bool rgba = false) {
    uint64_t hash = 14695981039346656037ull;
    if (bytes.size()%4) return 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const std::size_t offset = rgba && !(i & 1) ? i ^ 2 : i;
        hash = (hash ^ bytes[offset]) * 1099511628211ull;
    }
    return hash;
}
}
