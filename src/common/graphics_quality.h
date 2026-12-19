#pragma once
#include <atomic>
#include <cstdint>
#include "gpu/texture_sharpness.h"
#include "city_detail.h"

namespace crackdown {

struct GraphicsQuality {
    uint32_t distant_terrain = 0;
    uint32_t distant_cars = 0;
    uint32_t distant_npcs = 0;
    uint32_t view_distance = 0;
    uint32_t shadow_resolution = 0;
    uint32_t texture_sharpness = 0;
    bool hd_ui = false;
    bool operator==(const GraphicsQuality&) const = default;
};

// The settings file and native menu belong to the host. Guest and renderer workers
// read an immutable choice through atomic loads after the host applies it.
inline GraphicsQuality saved_quality;
inline std::atomic<bool> active_hd_ui{};
inline std::atomic<uint32_t> active_fov_percent{100};
inline std::atomic<uint32_t> active_terrain{}, active_cars{}, active_npcs{};
inline std::atomic<uint32_t> active_view_distance{}, active_shadow_side{};
inline uint32_t DistantTerrainLevel() { return active_terrain.load(std::memory_order_relaxed); }
inline uint32_t DistantCarsLevel() { return active_cars.load(std::memory_order_relaxed); }
inline uint32_t DistantNpcLevel() { return active_npcs.load(std::memory_order_relaxed); }
inline uint32_t ViewDistanceLevel() { return active_view_distance.load(std::memory_order_relaxed); }
inline uint32_t ShadowResolution() { return active_shadow_side.load(std::memory_order_relaxed); }

inline void ApplyGraphicsQuality(GraphicsQuality q) {
    if (q.distant_terrain > 2) q.distant_terrain = 0;
    // Extended only promoted trees and static objects in the combined setting.
    if (q.distant_cars != 2) q.distant_cars = 0;
    if (q.distant_npcs != 2) q.distant_npcs = 0;
    if (q.view_distance > 2) q.view_distance = 0;
    if (q.shadow_resolution != 512 && q.shadow_resolution != 1024 &&
        q.shadow_resolution != 2048 && q.shadow_resolution != 4096) q.shadow_resolution = 0;
    if (q.texture_sharpness > 2) q.texture_sharpness = 0;
    saved_quality = q;
    active_hd_ui.store(q.hd_ui, std::memory_order_relaxed);
    const bool city = CityDetailExperiment();
    active_terrain.store(city ? 2u : q.distant_terrain, std::memory_order_relaxed);
    active_cars.store(city ? 2u : q.distant_cars, std::memory_order_relaxed);
    active_npcs.store(city ? 2u : q.distant_npcs, std::memory_order_relaxed);
    active_view_distance.store(city ? 2u : q.view_distance, std::memory_order_relaxed);
    active_shadow_side.store(q.shadow_resolution, std::memory_order_relaxed);
    gpu::SetTextureSharpness(q.texture_sharpness == 1 ? 1 : q.texture_sharpness == 2 ? -1 : 0);
}

inline void LoadGraphicsQuality(const auto& table) {
    // Only migrate missing options. Explicit Original (zero) must override an old Max.
    auto q = saved_quality;
    if (table.contains("distant_lod")) {
        const uint32_t legacy = table["distant_lod"].value_or(0u);
        if (!table.contains("distant_terrain")) q.distant_terrain = legacy;
        if (!table.contains("distant_cars")) q.distant_cars = legacy;
        if (!table.contains("distant_npcs")) q.distant_npcs = legacy;
    }
    ApplyGraphicsQuality(q);
}
}
