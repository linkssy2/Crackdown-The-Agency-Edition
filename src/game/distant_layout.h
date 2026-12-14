#pragma once
#include "../common/title_update.h"
#include "kernel/kernel.h"

#include <initializer_list>

namespace crackdown {
// Keep the two builds side by side. Only omit the last word when both
// images have the exact same encoding at their respective addresses.
struct DistantSite {
    uint32_t disc, update, word, updateWord = word;
};

inline bool DistantLayoutMatches(std::initializer_list<DistantSite> sites) {
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
        image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
    for (const auto& site : sites) {
        const auto pc = ImageValue(site.disc, site.update);
        if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(site.word, site.updateWord)) return false;
    }
    return true;
}
}  // namespace crackdown
