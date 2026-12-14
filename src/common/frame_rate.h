#pragma once
#include <cstdint>

namespace crackdown {
// Use the host's saved values directly. Zero is unlimited, one follows
// the monitor containing the game window, and larger values are FPS.
extern bool gHighFrameRate;  // Derived from the frame limit; applied at a frame boundary.
void SetFrameRateLimit(uint32_t cap);
void InitializeFrameRate(uint32_t cap);
bool HighFrameRateSupported();
bool HighFrameRateActive();
uint32_t LimitFrameRate(uint32_t cap);
}
