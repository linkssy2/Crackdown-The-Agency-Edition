#pragma once
#include <atomic>
#include <cstdint>

namespace crackdown {
// Session only. Keep preferences out of both settings.toml and the save profile.
inline std::atomic<bool> new_campaign{false};
inline std::atomic<uint8_t> cheat_choices{0};
inline constexpr uint8_t kGodMode = 0x20, kInfiniteAmmo = 0x10;

// The title can grant the same powers itself (including Keys to the City).
// Undo only flags we set on this particular Agent.
struct AgentCheats {
    uint32_t owner = 0;
    uint8_t granted = 0;

    uint8_t Update(uint32_t character, uint8_t flags, uint8_t requested) {
        if (owner != character) {
            owner = character;
            granted = 0;
        }
        requested &= kGodMode | kInfiniteAmmo;
        const uint8_t result = (flags & ~granted) | requested;
        granted = requested & (granted | ~flags);
        return result;
    }
};
} // namespace crackdown
