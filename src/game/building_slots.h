#pragma once
#include <cstdint>

namespace crackdown {
// Upper bound for the detail pool. The physical allocator can admit fewer.
inline constexpr uint32_t kMaxDetailedBuildingSlots = 28;
}
