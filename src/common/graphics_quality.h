#pragma once
#include <atomic>
#include <cstdint>
#include "gpu/texture_sharpness.h"

namespace crackdown {

struct GraphicsQuality {
    uint32_t distant_lod = 0;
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
inline std::atomic<uint32_t> active_lod{}, active_view_distance{}, active_shadow_side{};
inline uint32_t DistantLodLevel() { return active_lod.load(std::memory_order_relaxed); }
inline uint32_t ViewDistanceLevel() { return active_view_distance.load(std::memory_order_relaxed); }
inline uint32_t ShadowResolution() { return active_shadow_side.load(std::memory_order_relaxed); }

inline void ApplyGraphicsQuality(GraphicsQuality q) {
    if (q.distant_lod > 2) q.distant_lod = 0;
    if (q.view_distance > 2) q.view_distance = 0;
    if (q.shadow_resolution != 512 && q.shadow_resolution != 1024 &&
        q.shadow_resolution != 2048 && q.shadow_resolution != 4096) q.shadow_resolution = 0;
    if (q.texture_sharpness > 2) q.texture_sharpness = 0;
    saved_quality = q;
    active_hd_ui.store(q.hd_ui, std::memory_order_relaxed);
    active_lod.store(q.distant_lod, std::memory_order_relaxed);
    active_view_distance.store(q.view_distance, std::memory_order_relaxed);
    active_shadow_side.store(q.shadow_resolution, std::memory_order_relaxed);
    gpu::SetTextureSharpness(q.texture_sharpness == 1 ? 1 : q.texture_sharpness == 2 ? -1 : 0);
}
}
