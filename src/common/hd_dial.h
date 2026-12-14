#pragma once

namespace gpu::texturedumper { struct Image; }

namespace crackdown {
// Only called for exact HUD package matches, after the native mips exist.
void AddDialArt(gpu::texturedumper::Image& image);
}
