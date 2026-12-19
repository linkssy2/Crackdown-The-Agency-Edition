#pragma once
#include "../common/city_detail.h"
#include <cstdint>

namespace crackdown {
// Upper bound for the detail pool. The physical allocator can admit fewer.
inline constexpr uint32_t kMaxDetailedBuildingSlots = 28;
inline constexpr uint32_t kCityDetailedBuildingSlots = 36;
inline constexpr uint32_t kWorldDetailedBuildingSlots = 128;
inline uint32_t DetailedBuildingSlotLimit() {
    if (NativeWorldStreaming()) return kWorldDetailedBuildingSlots;
    return CityDetailExperiment() ? kCityDetailedBuildingSlots : kMaxDetailedBuildingSlots;
}

// Only spans fully contained in one live, virtual-backed render block.
bool WorldGeometryRange(uint32_t address, uint32_t bytes);
uint32_t InstalledSkylineGroups(const uint8_t* base, uint32_t manager);
}
