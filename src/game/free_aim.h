#pragma once
#include <cstdint>

namespace free_aim {
bool Player(const uint8_t* base, uint32_t player);
bool Target(const uint8_t* base, uint32_t target);
bool Camera(const uint8_t* base, uint32_t camera);
}
