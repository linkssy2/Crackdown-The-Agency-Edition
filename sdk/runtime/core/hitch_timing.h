#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace hitch {

// One opt-in launch. No clock reads or counter traffic in the default path.
inline const bool enabled = [] {
    const char* value = std::getenv("XEX_HITCH_TRACE");
    return value && std::strcmp(value, "1") == 0;
}();

// The window thread publishes each transition, including a pause and resume
// between two presents. No renderer callback into the input/UI lock.
inline std::atomic<uint64_t> context{0};
inline void SetContext(bool playing, bool driving) {
    if (!enabled) return;
    const uint64_t state = playing ? (driving ? 3 : 1) : 0;
    const uint64_t prior = context.load(std::memory_order_relaxed);
    if ((prior & 3) != state) context.store(((prior & ~3ull) + 4) | state, std::memory_order_relaxed);
}
inline bool Active() { return enabled && (context.load(std::memory_order_relaxed) & 1); }
inline uint64_t Now() {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
inline uint64_t Start() { return Active() ? Now() : 0; }
inline double Ms(uint64_t ns) { return double(ns) / 1e6; }

// Durations count completed work between DXGI Present entries. Work can
// overlap across threads. Join is included in Record, and is the exposed
// wait after concurrent preparation on an ahead batch.
enum Phase { Idle, Record, Join, GpuFence, GuestQueue, Pace, Detach, WaitReaders, Read, Count };
inline std::array<std::atomic<uint64_t>, Count> elapsed{};
struct Timer {
    Phase phase;
    uint64_t start = Start();
    ~Timer() {
        if (start) elapsed[phase].fetch_add(Now() - start, std::memory_order_relaxed);
    }
};

// The producer stamp travels with the Present command. A renderer can be
// one frame behind, so the latest wall-clock producer stamp is insufficient.
inline thread_local uint64_t issued = 0;
struct Sample {
    uint64_t epoch = 0, at = 0, queued = 0;
    std::array<uint64_t, Count> totals{};
};
struct Recorder {
    Sample prior{};
    uint64_t usual = 0, interval = 0, issue_interval = 0, backlog = 0, last_swap = 0;
    std::array<uint64_t, Count> delta{};

    bool Observe(const Sample& next) {
        const auto old = prior;
        prior = next;
        if (!(next.epoch & 1) || old.epoch != next.epoch || !old.queued ||
            next.at <= old.at || next.queued <= old.queued || next.queued > next.at) {
            usual = 0;
            return false;
        }
        interval = next.at - old.at;
        issue_interval = next.queued - old.queued;
        backlog = next.at - next.queued;
        for (unsigned i = 0; i < Count; ++i) delta[i] = next.totals[i] - old.totals[i];
        // Ignore steady caps (30/60/120) and ordinary scheduler jitter.
        const bool spike = usual && interval >= 14000000 && interval >= usual + usual / 2;
        const auto paced = usual && interval > 2 * usual ? 2 * usual : interval;
        usual = usual ? (usual * 15 + paced) / 16 : interval;
        return spike;
    }
    bool Boundary() {
        Sample sample;
        sample.epoch = context.load(std::memory_order_relaxed);
        if (sample.epoch & 1) {
            sample.at = Now();
            sample.queued = issued;
            for (unsigned i = 0; i < Count; ++i) sample.totals[i] = elapsed[i].load(std::memory_order_relaxed);
        }
        return Observe(sample);
    }
    double Time(Phase phase) const { return Ms(delta[phase]); }
};
}  // namespace hitch
