#pragma once

#include <cstdint>
#include <span>

namespace gpu::texturedumper { struct Image; }

namespace crackdown {
void WarmHdButtons();
bool HdButton(uint32_t width, uint32_t height, std::span<const uint8_t> rgba,
              gpu::texturedumper::Image& result);
}
