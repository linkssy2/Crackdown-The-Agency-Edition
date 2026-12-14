#pragma once

#include "../common/title_update.h"
#include "kernel/kernel.h"

#include <cstdint>
#include <span>

namespace crackdown {
namespace people {
// TU6 keeps a separate pool for the large close-range simulation records.
// Only the compact 352-byte actor array is indexed by the pedestrian slots.
inline uint32_t Pool() { return ImageValue(0x82E61D30, 0x82EF8010); }
inline uint32_t Stride() { return ImageValue(672, 352); }
inline uint32_t DrawOffset() { return ImageValue(0xF855C, 0x92C60); }

struct Site { uint32_t pc, word; };
inline bool Matches(std::span<const Site> disc, std::span<const Site> update) {
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
        image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
    for (auto [pc, word] : tu6 ? update : disc)
        if (!image.Contains(pc, 4) || kernel::R32(pc) != word) return false;
    return true;
}
}  // namespace people

uint32_t PedestrianCapacity();
uint32_t PedestrianActive();
uint32_t PedestrianActors();
uint32_t PedestrianDrawQueue();
}
