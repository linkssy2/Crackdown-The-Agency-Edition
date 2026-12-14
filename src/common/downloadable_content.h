#pragma once

#include "xam/marketplace.h"
#include "native_menu_assets.h"

namespace crackdown {

inline void ConfigureDownloadableContent(uint32_t title, uint32_t entry) {
    // Independent containers. Both include agent assets and must remain distinct.
    static constexpr xam::MarketplaceSource packs[] = {
        {"AA10729E62721B4EAF674486684E31CD9B94AC4F4D", 92962816, "f898a0f749e90344f5c914eebc64361de097f72d",
         MountFreeForAllMenus},
        {"E4DDBC100F97B6954B84E82ED807E79B5A4314C04D", 9089024, "f9263bd849255cbdaf8ffc58cdcea57250eed807"},
    };
    xam::ConfigureMarketplace(packs, title == 0x4D5307DC && entry == 0x827CF278);
}

}  // namespace crackdown
