#include "xdk/hle.h"
#include "../common/title_update.h"
#include "kernel/memory.h"

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace {

bool Enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("XEX_AUDIO_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return enabled && !crackdown::tu6;
}

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}

bool MusicBank(uint32_t bank) {
    if (!Readable(bank, 0xA5)) return false;
    constexpr char name[] = "Music";
    for (unsigned i = 0; i < sizeof(name); ++i)
        if (kernel::R8(bank + i) != uint8_t(name[i])) return false;
    return true;
}

float FloatAt(uint32_t address) {
    return std::bit_cast<float>(kernel::R32(address));
}

// Log distinct states, not every frame. Music has its own budget so menu sounds
// cannot consume the useful diagnostics before the player reaches a vehicle.
template <size_t N>
struct SeenStates {
    std::mutex mutex;
    std::array<std::array<uint32_t, 6>, N> states{};
    size_t count = 0;

    bool Add(std::array<uint32_t, 6> state) {
        std::lock_guard lock(mutex);
        for (size_t i = 0; i < count; ++i)
            if (states[i] == state) return false;
        if (count == N) return false;
        states[count++] = state;
        return true;
    }
};

struct MusicRequest {
    uint32_t bank = 0, track = 0, context = 0, caller = 0, before = 0;
    uint32_t state = 0, bypass = 0;
    float scale = 0, gain = 0, range = 0, attenuation = 0, threshold = 0;
};

MusicRequest ReadMusicRequest(const PPCContext& ctx) {
    MusicRequest trace;
    if (!Enabled() || !MusicBank(uint32_t(ctx.r[4]))) return trace;
    const uint32_t sound = uint32_t(ctx.r[5]);
    const uint32_t context = uint32_t(ctx.r[8]);
    const uint32_t stack = uint32_t(ctx.r[1]);
    if (!Readable(sound, 0x30) || !Readable(context, 0x84) || !Readable(stack, 0x60)) return trace;
    trace.bank = uint32_t(ctx.r[4]);
    trace.track = uint32_t(ctx.r[3]);
    trace.context = context;
    trace.caller = uint32_t(ctx.lr);
    trace.before = kernel::R32(0x82DE2454);
    trace.state = kernel::R8(trace.bank + 0xA4);
    trace.bypass = kernel::R8(stack + 0x5F);
    trace.scale = float(ctx.f[1]);
    trace.gain = float(ctx.f[2]);
    trace.range = FloatAt(sound + 4);
    trace.attenuation = FloatAt(context + 0x80);
    trace.threshold = FloatAt(0x82BAA60C);
    return trace;
}

void TraceMusicRequest(const MusicRequest& trace) {
    if (!trace.bank) return;
    const uint32_t after = kernel::R32(0x82DE2454);
    const uint32_t queued = after == trace.before + 1;
    const float level = (trace.range - trace.attenuation) * trace.scale;
    const float threshold = trace.threshold * trace.scale;
    const uint32_t gate = !std::isfinite(level) || !std::isfinite(threshold) ? 2 : level > threshold;
    static SeenStates<32> seen;
    if (!seen.Add({trace.bank, trace.track, trace.context, queued,
                   trace.state | trace.bypass << 8, gate | uint32_t(trace.before >= 500) << 8})) return;
    LOGR("audio-title: Music request track=%u bank=%08X context=%08X lr=%08X queued=%u "
         "requests=%u->%u bankState=%u bypass=%u scale=%.7g gain=%.7g range=%.7g attenuation=%.7g "
         "level=%.7g threshold=%.7g (derived gate; original function unchanged)",
         trace.track, trace.bank, trace.context, trace.caller, queued, trace.before, after,
         trace.state, trace.bypass, trace.scale, trace.gain, trace.range, trace.attenuation, level, threshold);
}

struct MusicAllocation {
    uint32_t request = 0, bank = 0, track = 0, priority = 0, status_out = 0;
};

MusicAllocation ReadMusicAllocation(const PPCContext& ctx) {
    MusicAllocation trace;
    // The original worker preserves its request in r28 at this exact call site.
    const uint32_t request = uint32_t(ctx.r[28]);
    if (!Enabled() || uint32_t(ctx.lr) != 0x82250854 || !Readable(request, 0x68)) return trace;
    const uint32_t bank = kernel::R32(request + 0x2C);
    if (!MusicBank(bank)) return trace;
    trace = {request, bank, kernel::R32(request + 0x38), uint32_t(ctx.r[3]), uint32_t(ctx.r[4])};
    return trace;
}

void TraceMusicAllocation(const MusicAllocation& trace, uint32_t result) {
    if (!trace.request || !Readable(0x82D33C58, 8 * 0x58)) return;
    uint32_t signature = 2166136261u;
    for (uint32_t i = 0; i < 8; ++i) {
        const uint32_t slot = 0x82D33C58 + i * 0x58;
        for (uint32_t value : {kernel::R32(slot + 4), kernel::R32(slot + 8),
                               uint32_t(kernel::R8(slot + 0x4C)), uint32_t(kernel::R8(slot + 0x4D))})
            signature = (signature ^ value) * 16777619u;
    }
    static SeenStates<16> successes, failures;
    auto& seen = result ? successes : failures;
    const uint32_t status = Readable(trace.status_out, 1) ? kernel::R8(trace.status_out) : UINT32_MAX;
    if (!seen.Add({trace.bank, trace.track, uint32_t(result != 0), status, result ? 0 : signature, 0})) return;
    LOGR("audio-title: Music stream allocation track=%u request=%08X priority=%u result=%08X status=%u",
         trace.track, trace.request, trace.priority, result, status);
    if (result) return;
    for (uint32_t i = 0; i < 8; ++i) {
        const uint32_t slot = 0x82D33C58 + i * 0x58;
        LOGR("audio-title: stream slot=%u priority=%u bank=%08X wave=%u source=%08X allocated=%u "
             "steal=%u queueRead=%u queueWrite=%u readPending=%u eof=%u",
             i, kernel::R32(slot), kernel::R32(slot + 4), kernel::R32(slot + 8), kernel::R32(slot + 0xC),
             unsigned(kernel::R8(slot + 0x4C)), unsigned(kernel::R8(slot + 0x4D)),
             kernel::R32(slot + 0x24), kernel::R32(slot + 0x28), kernel::R32(slot + 0x34),
             unsigned(kernel::R8(slot + 0x4F)));
    }
}

struct SetupTrace {
    std::array<char, 65> name{};
    uint32_t instance = 0, bank = 0, header = 0, wave = 0, caller = 0, index = 0;
};

SetupTrace TraceSetup(uint32_t instance, uint32_t bank, uint32_t wave, uint32_t caller) {
    SetupTrace trace;
    if (!Enabled()) return trace;
    trace.instance = instance;
    trace.bank = bank;
    trace.wave = wave;
    trace.caller = caller;
    std::strcpy(trace.name.data(), "<unreadable>");
    // Base-disc bank routines load this header through bank+8; its fixed ASCII name follows flags/count.
    if (Readable(bank, 12)) trace.header = kernel::R32(bank + 8);
    if (Readable(trace.header, 72)) {
        for (uint32_t i = 0; i < 64; ++i) {
            const uint8_t c = kernel::R8(trace.header + 8 + i);
            trace.name[i] = c >= 32 && c < 127 ? char(c) : c ? '?' : '\0';
            if (!c) break;
        }
    }
    const unsigned category = std::strncmp(trace.name.data(), "Music", 5) == 0 ? 0 :
                              std::strncmp(trace.name.data(), "VOA_Eng", 7) == 0 ? 1 : 2;
    static std::atomic<uint32_t> counts[3]{};
    const uint32_t limit = category == 2 ? 16 : 64;
    if (counts[category].load(std::memory_order_relaxed) >= limit) return trace;
    const uint32_t index = counts[category].fetch_add(1, std::memory_order_relaxed);
    if (index >= limit) return trace;
    trace.index = index + 1;
    LOGR("audio-title: setup request #%u/%u bank=%s bankPtr=%08X header=%08X wave=%u instance=%08X lr=%08X",
         trace.index, limit, trace.name.data(), bank, trace.header, wave, instance, caller);
    return trace;
}

void TraceSetupResult(const SetupTrace& trace) {
    if (!trace.index) return;
    if (!Readable(trace.instance, 0x11)) {
        LOGR("audio-title: setup result #%u bank=%s instance=%08X unreadable",
             trace.index, trace.name.data(), trace.instance);
        return;
    }
    LOGR("audio-title: setup result #%u bank=%s wave=%u instance=%08X source=%08X stream=%08X "
         "state=%u deadline=%d elapsed=%u",
         trace.index, trace.name.data(), trace.wave, trace.instance,
         kernel::R32(trace.instance), kernel::R32(trace.instance + 4),
         unsigned(kernel::R8(trace.instance + 0x10)), int32_t(kernel::R32(trace.instance + 8)),
         kernel::R32(trace.instance + 0xC));
}

void TraceCadence() {
    if (!Enabled()) return;
    static std::atomic<bool> complete{false};
    if (complete.load(std::memory_order_relaxed)) return;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    if (complete.load(std::memory_order_relaxed)) return;
    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now();
    const int64_t guest = kernel::GuestNs();
    static auto wall_start = now;
    static int64_t guest_start = guest;
    static uint32_t calls = 0, windows = 0;
    static bool started = false;
    if (!started) {
        started = true;
        return;
    }
    if (++calls < 120) return;
    const double wall_ms = std::chrono::duration<double, std::milli>(now - wall_start).count();
    const double guest_ms = double(guest - guest_start) / 1e6;
    LOGR("audio-title: update cadence window=%u/16 updates=120 wall_ms=%.3f wall_hz=%.3f "
         "guest_ms=%.3f guest_hz=%.3f (wall includes focus pauses; guest clock excludes them)",
         ++windows, wall_ms, wall_ms > 0 ? 120000.0 / wall_ms : 0,
         guest_ms, guest_ms > 0 ? 120000.0 / guest_ms : 0);
    wall_start = now;
    guest_start = guest;
    calls = 0;
    complete.store(windows == 16, std::memory_order_relaxed);
}

}  // namespace

PPC_EXTERN_FUNC(__imp__sub_8225AB30);
PPC_EXTERN_FUNC(__imp__sub_82250F90);
PPC_EXTERN_FUNC(__imp__sub_8224F580);
PPC_EXTERN_FUNC(__imp__sub_8225BCB0);

PPC_FUNC(sub_8225AB30) {
    const SetupTrace trace = TraceSetup(uint32_t(ctx.r[3]), uint32_t(ctx.r[4]), uint32_t(ctx.r[5]), uint32_t(ctx.lr));
    __imp__sub_8225AB30(ctx, base);
    TraceSetupResult(trace);
}

PPC_FUNC(sub_82250F90) {
    TraceCadence();
    __imp__sub_82250F90(ctx, base);
}

PPC_FUNC(sub_8224F580) {
    const MusicRequest trace = ReadMusicRequest(ctx);
    __imp__sub_8224F580(ctx, base);
    TraceMusicRequest(trace);
}

PPC_FUNC(sub_8225BCB0) {
    const MusicAllocation trace = ReadMusicAllocation(ctx);
    __imp__sub_8225BCB0(ctx, base);
    TraceMusicAllocation(trace, uint32_t(ctx.r[3]));
}
