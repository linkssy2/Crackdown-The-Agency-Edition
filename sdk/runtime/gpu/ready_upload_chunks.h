#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace gpu {

// Seven worker lanes can each need a second chunk in three in-flight frames.
// Keep six additional chunks available for uneven demand across lanes.
inline constexpr size_t kWorkerBurst = 6;
inline constexpr size_t kMaxWorkerReserve = 7 * 3 + kWorkerBurst;

// Limit the one spare texture heap to 1/16 of remaining local memory.
inline constexpr uint64_t kTextureHeapSize = 128ull << 20;
inline constexpr bool CanReserveTextureHeap(uint64_t budget, uint64_t usage) {
    return usage < budget && (budget - usage) / 16 >= kTextureHeapSize;
}

// Three successive frames can grow independent serial rings before the first
// refill completes. Preserve the worker reserve within 1/16 of free headroom.
inline constexpr std::pair<size_t, size_t> UploadReserve(uint64_t available, bool bursts,
                                                         uint64_t lane, uint64_t serial, size_t frames) {
    uint64_t budget = available / 16;
    if (!bursts || budget < 4 * lane + serial) return {size_t(std::min<uint64_t>(4, budget / lane)), 0};
    const auto workers = std::min<uint64_t>(2 * kWorkerBurst, (budget - serial) / lane);
    const auto serials = std::min<uint64_t>(frames, (budget - workers * lane) / serial);
    // Only grow the worker supply after covering the existing serial reserve.
    if (serials < frames) return {size_t(workers), size_t(serials)};
    return {size_t(std::min<uint64_t>(kMaxWorkerReserve, (budget - serials * serial) / lane)), frames};
}

// Only newly created, never submitted resources enter the ready queue. The
// lane owns fence checks. Retired buffers go only to destruction, never reuse.
template<class Chunk>
class ReadyUploadChunks {
public:
    static constexpr size_t kCapacity = 4;
    static constexpr size_t kMaxCapacity = kMaxWorkerReserve;
    struct Counters { uint64_t hits, misses, contended; };

    explicit ReadyUploadChunks(std::function<std::optional<Chunk>()> create, size_t requested_capacity = kCapacity)
        : capacity_(std::clamp(requested_capacity, size_t{1}, kMaxCapacity)),
          worker_([this, create = std::move(create)] { Fill(create); }) {}
    size_t Capacity() const noexcept { return capacity_; }
    ~ReadyUploadChunks() {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_one();
        worker_.join();
    }

    // Charge a busy ring's second chunk against the reserve. Smaller pools
    // still refill on every take. Larger pools retain six slots for bursts.
    std::optional<Chunk> TryTake(bool* keep_in_ring = nullptr) {
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock) {
            contended_.fetch_add(1, std::memory_order_relaxed);
            return {};
        }
        if (!count_) {
            empty_.fetch_add(1, std::memory_order_relaxed);
            return {};
        }
        Chunk chunk = std::move(ready_[--count_]);
        hits_.fetch_add(1, std::memory_order_relaxed);
        if (keep_in_ring) {
            *keep_in_ring = capacity_ >= 2 * kWorkerBurst && assigned_ + kWorkerBurst < capacity_;
            if (*keep_in_ring) {
                ++assigned_;
                return chunk;  // no change in combined supply, no refill
            }
        }
        lock.unlock();
        changed_.notify_one();
        return chunk;
    }

    // Driver teardown can take longer than a frame. Leave ownership with the
    // caller on contention, shutdown or overflow so cleanup always progresses.
    bool TryRetire(Chunk& chunk) {
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || stopping_ || retired_count_ == retired_.size()) return false;
        retired_[retired_count_++] = std::move(chunk);
        lock.unlock();
        changed_.notify_one();
        return true;
    }

    Counters TakeCounters() noexcept {
        const auto contended = contended_.exchange(0, std::memory_order_relaxed);
        const auto empty = empty_.exchange(0, std::memory_order_relaxed);
        return {hits_.exchange(0, std::memory_order_relaxed), empty + contended, contended};
    }

private:
    void Fill(const std::function<std::optional<Chunk>()>& create) {
        std::unique_lock lock(mutex_);
        for (;;) {
            changed_.wait(lock, [&] { return stopping_ || retired_count_ || count_ + assigned_ < capacity_; });
            if (retired_count_) {
                auto released = std::move(retired_[--retired_count_]);
                lock.unlock();
                released = Chunk{};
                lock.lock();
                continue;
            }
            if (stopping_) return;
            lock.unlock();
            std::optional<Chunk> chunk;
            try { chunk = create(); }
            catch (...) { chunk.reset(); }
            lock.lock();
            if (stopping_) {
                lock.unlock();
                chunk.reset();
                lock.lock();
                continue;
            }
            if (!chunk) {
                // Relieve allocation pressure. Resource destruction can enter the driver, so do it unlocked.
                stopping_ = true;
                auto released = std::move(ready_);
                auto retired = std::move(retired_);
                retired_count_ = count_ = 0;
                lock.unlock();
                return;
            }
            ready_[count_++] = std::move(*chunk);
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    const size_t capacity_;
    std::array<Chunk, kMaxCapacity> ready_{};
    size_t count_ = 0, assigned_ = 0;
    std::array<Chunk, kCapacity> retired_{};
    size_t retired_count_ = 0;
    bool stopping_ = false;
    std::atomic<uint64_t> hits_{0}, empty_{0}, contended_{0};
    std::thread worker_;
};

} // namespace gpu
