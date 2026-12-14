#pragma once

#include <cstdint>
#include <span>

namespace gpu::texturedumper {
struct Image;
}

namespace crackdown {
inline bool HdFontCandidate(uint32_t width, uint32_t height) {
    return (width == 1024 && height == 2048) || (width == 2048 && height == 1024);
}

// Host-order BC2 blocks, without a DDS header. The prompt sheet varies with keyboard layout.
void RegisterHdPromptFont(std::span<const uint8_t> bc2, std::span<const uint8_t> abc);
bool HdFont(uint32_t width, uint32_t height, std::span<const uint8_t> bc2, gpu::texturedumper::Image& result);
} // namespace crackdown
