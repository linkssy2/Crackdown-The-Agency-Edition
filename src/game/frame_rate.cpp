#include "../common/title_update.h"
#include "../common/frame_rate.h"
#include "kernel/kernel.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace frame_rate {
constexpr float kStockStep = 1.0f / 30.0f;
constexpr float kShortStep = 1.0f / 32.0f;
std::atomic<uint32_t> requested_cap{30};
std::atomic<bool> supported{false};
// Zero is the unchanged stock mode; one word publishes mode and both clock units coherently.
std::atomic<uint32_t> frame_ms{0};
// LimitFrameRate is called only by host Pace. Consume at most one native delay
// per new paced swap, retaining the native limiter in nonpresenting/loading loops.
std::atomic<uint64_t> paced_swaps{0}, consumed_pace{0};
std::mutex frame_mutex;
int64_t last_frame = 0;
double ms_carry = 0;
uint32_t native_cap = 32;  // Accessed only under frame_mutex, like the guest cap write.

bool Readable(uint32_t a, uint32_t bytes) {
    if (!a || a > UINT32_MAX - bytes) return false;
    for (uint64_t p = a; p < uint64_t(a) + bytes; p = (p & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

// The two images have independent instruction and clock validation pairs.
constexpr struct Signature { uint32_t address, word, updated_address, updated_word; } signatures[] = {
    {0x82BAA330, 32, 0x82C3A9A4, 0x00000020},
        {0x820ED704, 0x3D088889, 0x820F8084, 0x3D088889},
        {0x826A7718, 0x997F4D19, 0x8272F840, 0x997FBA1A},
        {0x826A771C, 0x3D6082BA, 0x8272F844, 0x3D6082C3},
        {0x826A7764, 0xEC200372, 0x8272F88C, 0xEC200372},
        {0x826A7768, 0xD0210058, 0x8272F890, 0xD0210058},
        {0x826A78C0, 0x814AA330, 0x8272F9E8, 0x814AA9A4},
        {0x826A78D4, 0x7C6B5050, 0x8272F9FC, 0x7C6B5050},
        {0x826A78D8, 0x4809BEB1, 0x8272FA00, 0x4809D109},
        {0x82743788, 0x38800000, 0x827CCB08, 0x38800000},
        {0x8274378C, 0x48002D94, 0x827CCB0C, 0x48002EE4},
        {0x8254C590, 0xEC200372, 0x825B7048, 0xEC200372},
        {0x8254C594, 0x4E800020, 0x825B704C, 0x4E800020},
        {0x82287170, 0x39600021, 0x822AE220, 0x39600021},
        {0x82388E74, 0x39200021, 0x823C8FE4, 0x39200021},
        {0x823F0EB4, 0x39600021, 0x8243AE24, 0x39600021},
        {0x8248F254, 0x39600021, 0x824E20EC, 0x39600021},
        {0x824F9CF8, 0x39400021, 0x8255C690, 0x39400021},
        {0x824FB3E4, 0x39400021, 0x8255DE24, 0x39400021},
        {0x82505ED0, 0x39200021, 0x82569AF0, 0x39200021},
        {0x8257AAE8, 0x39600021, 0x825E54FC, 0x39600021},
        {0x8259A3A8, 0x39600021, 0x82605AF8, 0x39600021},
        {0x825E120C, 0x3B600021, 0x82652F6C, 0x3B600021},
        {0x82651768, 0x39600021, 0x826C9DD8, 0x39600021},
        {0x826517CC, 0x39600021, 0x826C9E3C, 0x39600021},
        {0x826A78F4, 0x39600021, 0x8272FA1C, 0x39600021},
        {0x823308DC, 0xC00AD7CC, 0x82365AA4, 0xC00A8154},
        {0x823308E0, 0xEC0D0032, 0x82365AA8, 0xEC0D0032},
        {0x823FF534, 0xC1AAF2B4, 0x8244D8D4, 0xC1AA27E0},
        {0x823FF538, 0xEC00682A, 0x8244D8D8, 0xEC00682A},
        {0x822A9EA0, 0xFEE00890, 0x822D27C8, 0xFEE00890},
        {0x822AB39C, 0x14000190, 0x822D3C78, 0x14000190},
        {0x822AB3AC, 0xD0130000, 0x822D3C88, 0xD0130000},
        {0x822AB3B0, 0xFF006800, 0x822D3C8C, 0xFF006800},
        {0x822B5634, 0xEC00A024, 0x822DBB30, 0xEC00A024},
        {0x822B5638, 0xFC000050, 0x822DBB34, 0xFC000050},
        {0x822B563C, 0xD0180004, 0x822DBB38, 0xD0180004},
        {0x822F87C8, 0x39200004, 0x8232A2F0, 0x39200004},
        {0x822F87CC, 0x11A030C3, 0x8232A2F4, 0x11A030C3},
        {0x822F87E4, 0x14006890, 0x8232A30C, 0x14006890},
        {0x822F87EC, 0x993F12F0, 0x8232A314, 0x993F0C11},
        {0x822F87F0, 0x993F12F1, 0x8232A318, 0x993F0C12},
        {0x82338718, 0xC1BF00B4, 0x8236D928, 0xC1BF00A0},
        {0x8233871C, 0xEC000372, 0x8236D92C, 0xEC000372},
        {0x8225AB74, 0x92B9000C, 0x8227F8E4, 0x92B9000C},
        {0x8225B254, 0x396B0001, 0x8227FFC4, 0x396B0001},
        {0x8225B258, 0x917E000C, 0x8227FFC8, 0x917E000C},
        {0x824A1708, 0x7D8802A6, 0x824F4600, 0x7D8802A6},
        {0x824A1728, 0x813F0044, 0x824F4620, 0x813F0044},
        {0x824A1744, 0x7C9D2378, 0x824F463C, 0x7C9D2378},
};

uint32_t Advance(int64_t now) {
    // GuestNs excludes focus pauses. Bound loading/hitch steps as the original audit requires.
    // Preserve the established 16ms first-frame seed when no elapsed history exists.
    // Later frames, including live 60/120 changes, use measured time rather than the requested cap.
    double dt = last_frame && now > last_frame ? double(now - last_frame) * 1e-9 : 1.0 / 60.0;
    last_frame = now;
    // Zero milliseconds is reserved for stock timing. Carry sub-millisecond
    // fractions without accelerating simulation on displays above 240 Hz.
    ms_carry += std::clamp(dt, 0.001, 1.0 / 20.0) * 1000.0;
    const uint32_t ms = uint32_t(std::floor(ms_carry));
    ms_carry -= ms;
    return ms;
}

void Milliseconds(PPCContext& ctx, unsigned reg) {
    const uint32_t ms = frame_ms.load(std::memory_order_relaxed);
    if (ms) ctx.r[reg] = ms;
}

struct VehicleTime { uint32_t chassis = 0; float pending = 0; int64_t seen = 0; };
std::mutex vehicle_mutex;
std::unordered_map<uint32_t, VehicleTime> vehicles;
float VehicleStep(uint32_t vehicle, uint32_t chassis, float dt, int64_t now) {
    std::lock_guard lock(vehicle_mutex);
    if (!frame_ms.load(std::memory_order_relaxed)) return dt;
    if (!std::isfinite(dt) || dt <= 0) {
        vehicles.erase(vehicle);
        return dt;
    }
    // Streamed-out vehicles do not retain fractional steps indefinitely or carry them into new objects.
    if (vehicles.size() > 1024)
        std::erase_if(vehicles, [now](const auto& e) { return now - e.second.seen > 2000000000ll; });
    auto& state = vehicles[vehicle];
    if (state.chassis != chassis || now - state.seen > 2000000000ll) state.pending = 0;
    state.chassis = chassis;
    state.seen = now;
    state.pending += dt;
    if (state.pending + dt * .5f < kStockStep) return 0;
    return std::exchange(state.pending, 0);
}

struct Timeout { uint32_t carry = 0, previous = 0; int64_t seen = 0; };
std::mutex timeout_mutex;
std::unordered_map<uint32_t, Timeout> timeouts;
void ResetTimeout(uint32_t instance) {
    if (!frame_ms.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(timeout_mutex);
    if (!frame_ms.load(std::memory_order_relaxed)) return;
    timeouts.erase(instance);
}
uint32_t TimeoutTick(uint32_t instance, uint32_t native_increment, int64_t now) {
    std::lock_guard lock(timeout_mutex);
    const uint32_t ms = frame_ms.load(std::memory_order_relaxed);
    if (!ms) return native_increment;
    if (timeouts.size() > 4096)
        std::erase_if(timeouts, [now](const auto& e) { return now - e.second.seen > 2000000000ll; });
    auto& t = timeouts[instance];
    const uint32_t before = native_increment - 1;
    if (before != t.previous) t.carry = 0;
    t.carry += ms * 30;
    const uint32_t whole = t.carry / 1000;
    t.carry %= 1000;
    t.seen = now;
    t.previous = before + whole;
    return t.previous;
}

void Begin(int64_t now) {
    std::lock_guard frame_lock(frame_mutex);
    const uint32_t cap = requested_cap.load(std::memory_order_relaxed);
    const bool enable = supported.load(std::memory_order_relaxed) && (cap < 2 || cap > 30);
    // These guest waits only throttle loops without a new presented frame.
    // SkipPacedNativeDelay consumes each host swap once, even on Unlimited.
    const uint32_t fallback_cap = enable ? (cap >= 2 && cap <= 60 ? 60 : 120) : 32;
    if (enable != bool(frame_ms.load(std::memory_order_relaxed))) {
        // Worker timeout/vehicle callbacks see either complete mode, never a cleared map with an old clock.
        std::scoped_lock workers(vehicle_mutex, timeout_mutex);
        vehicles.clear();
        timeouts.clear();
        last_frame = 0;
        ms_carry = 0;
        consumed_pace.store(paced_swaps.load(std::memory_order_relaxed), std::memory_order_relaxed);
        kernel::W32(crackdown::ImageValue(0x82BAA330, 0x82C3A9A4), fallback_cap);
        native_cap = fallback_cap;
        frame_ms.store(enable ? Advance(now) : 0, std::memory_order_relaxed);
        LOGR("Crackdown: high frame rate %s at frame boundary; native cap %u", enable ? "enabled" : "disabled", native_cap);
    } else if (enable) {
        if (native_cap != fallback_cap) {
            kernel::W32(crackdown::ImageValue(0x82BAA330, 0x82C3A9A4), fallback_cap);
            native_cap = fallback_cap;
            LOGR("Crackdown: frame limit changed at frame boundary; native cap %u", native_cap);
        }
        frame_ms.store(Advance(now), std::memory_order_relaxed);
    }
}
}  // namespace frame_rate

namespace crackdown {
bool gHighFrameRate = false;
void SetFrameRateLimit(uint32_t cap) {
    // Display refresh and Unlimited use the same measured clock as high manual limits.
    const bool value = cap < 2 || cap > 30;
    gHighFrameRate = value;
    frame_rate::requested_cap.store(cap, std::memory_order_relaxed);
}
bool HighFrameRateActive() { return frame_rate::frame_ms.load(std::memory_order_relaxed) != 0; }
bool HighFrameRateSupported() { return frame_rate::supported.load(std::memory_order_relaxed); }
uint32_t LimitFrameRate(uint32_t cap) {
    if (!HighFrameRateActive()) return cap;
    frame_rate::paced_swaps.fetch_add(1, std::memory_order_relaxed);
    // Pace resolves display refresh before this call. Only that setting
    // needs a fallback when Windows cannot read the current mode.
    if (!cap && frame_rate::requested_cap.load(std::memory_order_relaxed) == 1) return 60;
    return cap;
}

void InitializeFrameRate(uint32_t cap) {
    // Validate once before guest execution, including when the initial setting is off.
    if (HighFrameRateSupported()) return;
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 || image.entry != crackdown::ImageValue(0x82745DA8, 0x827CF278)) {
        LOGE("Crackdown: high frame rate disabled: unsupported image");
        return;
    }
    for (const auto& s : frame_rate::signatures) {
        const auto address = ImageValue(s.address, s.updated_address);
        if (!image.Contains(address, 4) || kernel::R32(address) != ImageValue(s.word, s.updated_word)) {
            LOGE("Crackdown: high frame rate disabled: image mismatch at %08X", address);
            return;
        }
    }
    SetFrameRateLimit(cap);
    frame_rate::supported.store(true, std::memory_order_relaxed);
    LOGR("Crackdown: %s frame limit, measured timing available",
         cap == 0 ? "unlimited" : cap == 1 ? "display refresh" : "manual");
}
}  // namespace crackdown

void BeginHighFrameRate(PPCContext&, uint8_t*) { frame_rate::Begin(kernel::GuestNs()); }

bool CollectLuaAtFrameBoundary(PPCContext& ctx, uint8_t*) {
    // Keep the allocator trigger and every other script heap limit intact.
    constexpr uint32_t limit_kib = 7 * 1024;
    static thread_local uint32_t armed_state = 0;
    const uint32_t state = uint32_t(ctx.r[3]), used_kib = uint32_t(ctx.r[11]);
    if (!crackdown::tu6 || !crackdown::HighFrameRateActive() || uint32_t(ctx.r[10]) != limit_kib || !state) {
        armed_state = 0;
        return false;
    }
    // A large live set must fall clear of the window before another early collection.
    if (used_kib < limit_kib - 64) armed_state = state;
    if (armed_state != state || used_kib < limit_kib - 16) return false;
    armed_state = 0;
    if (used_kib > limit_kib || !frame_rate::Readable(state, 20)) return false;
    const uint32_t global = kernel::R32(state + 16);
    return frame_rate::Readable(global, 36) && kernel::R32(global + 32) == limit_kib * 1024;
}

void SkipPacedNativeDelay(PPCContext& ctx, uint8_t*) {
    if (!crackdown::HighFrameRateActive()) return;
    const uint64_t paced = frame_rate::paced_swaps.load(std::memory_order_relaxed);
    uint64_t consumed = frame_rate::consumed_pace.load(std::memory_order_relaxed);
    if (paced > consumed && frame_rate::consumed_pace.compare_exchange_strong(
                                consumed, paced, std::memory_order_relaxed))
        ctx.r[3] = 0;  // Original Sleep(0) retains SuspendPoint/yield; only its redundant duration changes.
}
void ScaleGameStep(PPCContext& ctx, uint8_t*) {
    const uint32_t ms = frame_rate::frame_ms.load(std::memory_order_relaxed);
    if (ms) ctx.f[1] = float(ctx.f[1]) * (float(ms) * .001f * 30.0f);
}
void ScaleAnimationStep(PPCContext& ctx, uint8_t*) {
    const uint32_t ms = frame_rate::frame_ms.load(std::memory_order_relaxed);
    if (ms) ctx.f[0] = float(ms) * .001f;
}
void ScaleCosmeticStep(PPCContext& ctx, uint8_t*) {
    const uint32_t ms = frame_rate::frame_ms.load(std::memory_order_relaxed);
    if (ms) ctx.f[13] = float(ms) * .001f;
}
void ScaleStationaryDistanceSquared(PPCContext& ctx, uint8_t*) {
    // After half a second of tiny steps the controller can assume ground contact.
    // Normalize the measured distance squared once, using the step that produced
    // it. Both the current and next tick test it against fixed 30 Hz thresholds.
    const float dt = float(ctx.f[23]);
    if (!crackdown::HighFrameRateActive() || !(dt > 0 && dt < frame_rate::kStockStep)) return;
    const float scale = dt * 30.0f;
    const float distance2 = float(ctx.f[0]);
    if (distance2 > 0 && scale * scale > 0) ctx.f[0] = distance2 / (scale * scale);
}
void ScaleGroundSnap(PPCContext& ctx, uint8_t*) {
    const float dt = float(ctx.f[20]);
    if (crackdown::HighFrameRateActive() && std::isfinite(dt) && dt > 0 && dt < frame_rate::kShortStep)
        ctx.f[0] = float(ctx.f[0]) * (dt * 30.0f);
}
void ScaleLedgeAttach(PPCContext& ctx, uint8_t*) {
    // The first of four approach steps runs immediately. Keep the remaining
    // three 30 Hz intervals aligned with the grab animation before pulling up.
    const uint32_t ms = frame_rate::frame_ms.load(std::memory_order_relaxed);
    if (!ms || ms >= 33 || ctx.r[9] != 4) return;
    const uint32_t steps = 1 + (100 + ms / 2) / ms;
    if (steps <= 4) return;
    ctx.r[9] = steps;
    ctx.v[13] = (PPCVec)((PPCf32x4)ctx.v[13] * (4.0f / float(steps)));
}
void ScaleCrowdStep(PPCContext& ctx, uint8_t*) {
    const uint32_t ms = frame_rate::frame_ms.load(std::memory_order_relaxed);
    const float dt = float(ms) * .001f;
    if (ms && dt < frame_rate::kShortStep) ctx.f[13] = float(ctx.f[13]) * (dt * 30.0f);
}
void ResetWaveTimeout(PPCContext& ctx, uint8_t*) { frame_rate::ResetTimeout(uint32_t(ctx.r[25])); }
void ScaleWaveTimeout(PPCContext& ctx, uint8_t*) {
    if (crackdown::HighFrameRateActive())
        ctx.r[11] = frame_rate::TimeoutTick(uint32_t(ctx.r[30]), uint32_t(ctx.r[11]), kernel::GuestNs());
}

#define FRAME_MS(name, reg) void name(PPCContext& ctx, uint8_t*) { frame_rate::Milliseconds(ctx, reg); }
FRAME_MS(FrameMs82287170, 11)
FRAME_MS(FrameMs82388E74, 9)
FRAME_MS(FrameMs823F0EB4, 11)
FRAME_MS(FrameMs8248F254, 11)
FRAME_MS(FrameMs824F9CF8, 10)
FRAME_MS(FrameMs824FB3E4, 10)
FRAME_MS(FrameMs82505ED0, 9)
FRAME_MS(FrameMs8257AAE8, 11)
FRAME_MS(FrameMs8259A3A8, 11)
FRAME_MS(FrameMs825E120C, 27)
FRAME_MS(FrameMs82651768, 11)
FRAME_MS(FrameMs826517CC, 11)
FRAME_MS(FrameMs826A78F4, 11)
#undef FRAME_MS

PPC_EXTERN_FUNC(__imp__sub_824A1708);
PPC_FUNC(sub_824A1708) {
    const uint32_t vehicle = uint32_t(ctx.r[3]), info = uint32_t(ctx.r[4]), stack = uint32_t(ctx.r[1]);
    if (!crackdown::HighFrameRateActive() || !frame_rate::Readable(info, 16) ||
        vehicle > UINT32_MAX - 72 || !frame_rate::Readable(vehicle + 68, 4) ||
        stack < 0x80 || !frame_rate::Readable(stack - 0x80, 0x80) ||
        (uint64_t(info) < stack && uint64_t(info) + 16 > stack - 0x80)) {
        __imp__sub_824A1708(ctx, base);
        return;
    }
    const float dt = std::bit_cast<float>(kernel::R32(info + 8));
    const float elapsed = frame_rate::VehicleStep(vehicle, kernel::R32(vehicle + 68), dt, kernel::GuestNs());
    if (!std::isfinite(dt) || dt <= 0) {
        __imp__sub_824A1708(ctx, base);
        return;
    }
    if (elapsed == 0) return;  // Havok still integrates the chassis each physics step.
    if (elapsed == dt || !std::isfinite(elapsed)) {
        __imp__sub_824A1708(ctx, base);
        return;
    }
    // A private caller frame keeps hkStepInfo shared by other actions untouched.
    const uint32_t local = stack - 0x80 + 0x50;
    std::memmove(base + local, base + info, 16);
    kernel::W32(local + 8, std::bit_cast<uint32_t>(elapsed));
    kernel::W32(local + 12, std::bit_cast<uint32_t>(1.0f / elapsed));
    kernel::W32(stack - 0x80, stack);
    const uint64_t saved_sp = ctx.r[1];
    ctx.r[1] = stack - 0x80;
    ctx.r[4] = local;
    struct RestoreStack { PPCContext& c; uint64_t sp; ~RestoreStack() { c.r[1] = sp; } } restore{ctx, saved_sp};
    __imp__sub_824A1708(ctx, base);
}
