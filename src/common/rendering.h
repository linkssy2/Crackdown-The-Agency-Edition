#pragma once
#include <cstdint>

namespace crackdown {
extern bool gNativeDirectDraws;
void ConfigureRendering();
bool TextureReadback(uint32_t caller, uint32_t texture, uint32_t level, uint32_t flags);
}
