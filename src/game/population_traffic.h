#pragma once
#include "../common/title_update.h"
#include <atomic>
#include <cstdint>

namespace crackdown::traffic {
void InitializeTrafficAssets();
constexpr float activityRadius = 160.f;
constexpr float trafficFadeEnd = activityRadius + 5.f, trafficFadeStart = trafficFadeEnd - 20.f;
uint32_t ExtendedTrafficManager(uint32_t volume, uint8_t* base);
bool ApproachingRoad(uint32_t traffic, uint8_t* base, uint32_t* offset = nullptr);
bool VerifiedTrafficActivity();
bool WatchedCar(uint32_t actor, uint32_t volume, uint8_t* base);

struct TrafficSite {
    uint32_t pc, word, updatePc, updateWord;
};

constexpr uint32_t original = 1000, expanded = 1500;
inline uint32_t Pool() { return ImageValue(0x82FDE4B0, 0x8300EEA0); }
inline uint32_t Stride() { return ImageValue(480, 432); }
// Both images put the same view state immediately after the last car.
inline uint32_t NativeQueue() { return Pool() + 4032 + original * Stride() + 68; }
// The update reads ten pointers ahead. The secondary draw prefetches 80
// entries beyond either end. Pad both buffers in the same guest allocation.
inline uint32_t TableOffset() { return expanded * Stride(); }
inline uint32_t QueueOffset() { return TableOffset() + (expanded + 10 + 80) * 4; }
inline std::atomic<uint32_t> storage{};
inline uint32_t Storage() { return storage.load(std::memory_order_relaxed); }
inline uint32_t Capacity() { return Storage() ? expanded : original; }
inline uint32_t Actors() { const auto a = Storage(); return a ? a : Pool() + 4032; }
inline uint32_t Table() { const auto a = Storage(); return a ? a + TableOffset() : Pool() + 32; }
inline uint32_t Queue() { const auto a = Storage(); return a ? a + QueueOffset() : NativeQueue(); }
}
