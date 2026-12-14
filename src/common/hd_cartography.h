#pragma once

#include <cstdint>
#include <span>

namespace gpu::texturedumper { struct Image; }

namespace crackdown {
bool HdCartography(uint32_t width, uint32_t height, std::span<const uint8_t> bc1,
                   gpu::texturedumper::Image& result);
}
