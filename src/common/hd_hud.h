#pragma once

#include <cstdint>
#include <span>
#include <dxgiformat.h>

namespace gpu::texturedumper { struct Image; }

namespace crackdown {
bool HdHudCandidate(uint32_t width, uint32_t height);
bool HdHud(uint32_t width, uint32_t height, std::span<const uint8_t> bytes,
           gpu::texturedumper::Image& result);
bool HdHudSpriteCandidate(uint32_t width, uint32_t height, DXGI_FORMAT format);
bool HdHudSprite(uint32_t width, uint32_t height, DXGI_FORMAT format,
                 std::span<const uint8_t> bytes, gpu::texturedumper::Image& result);
}
