#include "../common/title_update.h"
#include "../common/cheats.h"
#include "../common/rexliveless.h"
#include "distant_layout.h"
#include "cpu/ppc_context.h"
#include "cpu/ppc_ops.h"
#include "kernel/memory.h"
#include "../common/mouse_input.h"
#include "../common/input_bindings.h"
#include "../common/pc_prompts.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <chrono>
#include <cstdint>

using crackdown::ImageValue;

namespace mouse_camera {
struct VehicleKey {
    uint32_t player = 0, character = 0, vehicle = 0, camera = 0;
    bool operator==(const VehicleKey&) const = default;
};
struct MouseAxis { double velocity = 0, idle = 0; bool hold = false; };
struct VehicleFilter { VehicleKey key; MouseAxis x, y; double last = 0; };
thread_local VehicleFilter vehicle_filter;

crackdown::MouseLook SmoothVehicleMouse(VehicleKey key, crackdown::MouseLook delta, double dt, double now, bool enabled) {
    constexpr double response = .008, settle = .032;
    auto& f = vehicle_filter;
    if (!enabled) { f = {}; return {}; }
    if (!(f.key == key)) f = {key};
    const bool gap = now - f.last > .1 || now < f.last;
    f.last = now;
    const bool invalid_step = !std::isfinite(dt) || dt <= 0 || dt > .1;
    if (gap || invalid_step) {
        // A slow frame invalidates smoothing history, not the chosen angle.
        f.x.velocity = f.y.velocity = f.x.idle = f.y.idle = 0;
        if (invalid_step) return delta;
    }
    const double weight = -std::expm1(-dt / response);
    auto axis = [&](MouseAxis& a, float motion) {
        if (!std::isfinite(motion)) { a = {}; return motion; }
        const double input = motion / dt, difference = a.velocity - input;
        double result = motion + difference * response * weight;
        a.velocity = input + difference * (1 - weight);
        a.idle = motion ? 0 : a.idle + dt;
        // Integrate the last tiny remainder once, so smoothing cannot lose gesture distance.
        if (a.idle >= settle) { result += a.velocity * response; a.velocity = 0; }
        return float(result);
    };
    return {axis(f.x, delta.x), axis(f.y, delta.y)};
}
bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}
uint32_t Word(const uint8_t* base, uint32_t address) {
    const auto* p = base + address;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
float Float(const uint8_t* base, uint32_t address) { return std::bit_cast<float>(Word(base, address)); }
void StoreFloat(uint8_t* base, uint32_t address, float value) {
    const uint32_t bits = std::bit_cast<uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) base[address + i] = uint8_t(bits >> (24 - i * 8));
}

uint32_t ActiveCharacter(const uint8_t* base, uint32_t player) {
    // Native primary-player setter82503730 and the update's own primary comparison82501048.
    // Secondary/remote updates must not consume local mouse motion or overwrite its driving state.
    if (!base || (player & 3) || !Readable(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4) ||
        player != Word(base, ImageValue(0x82DE3F3C, 0x82E7B3DC)) || player > UINT32_MAX - 0x128 ||
        !Readable(player + 0x124, 4)) return 0;
    const uint32_t component = Word(base, player + 0x124);
    if (component < 0x20 || (component & 3)) return 0;
    const uint32_t character = component - 0x20;
    if (character > UINT32_MAX - ImageValue(0x18C9, 0x1100) || !Readable(character + ImageValue(0x1551, 0xD91), 1) ||
        !Readable(character + ImageValue(0x18C8, 0x10FF), 1) || !(base[character + ImageValue(0x18C8, 0x10FF)] & 2)) return 0;
    return character;
}

void UpdateAgentCheats(uint8_t* base, uint32_t character) {
    using namespace crackdown;
    static AgentCheats agent;
    const auto requested = cheat_choices.load(std::memory_order_relaxed);
    if (!requested && !agent.granted) return;
    if (new_campaign.exchange(false)) agent = {};
    // Native SetGodMode / SetInfiniteAmmo and the damage and ammo consumers.
    static const bool supported = DistantLayoutMatches({
        {0x8213EE08, 0x8214F3C0, 0x8943234E, 0x89431BA0},
        {0x8213EE10, 0x8214F3C8, 0x516A2EB4},
        {0x8213EE14, 0x8214F3CC, 0x9943234E, 0x99431BA0},
        {0x8213EE28, 0x8214F3E0, 0x516A26F6},
        {0x8213EE2C, 0x8214F3E4, 0x9943234E, 0x99431BA0},
        {0x822A38EC, 0x822CC524, 0x897A234E, 0x897B1BA0},
        {0x822A38F0, 0x822CC528, 0x556B06B4},
        {0x82310530, 0x82343534, 0x894A234E, 0x894A1BA0},
        {0x82310534, 0x82343538, 0x554A06F6}});
    const uint32_t offset = ImageValue(0x234E, 0x1BA0);
    const uint32_t coop = ImageValue(0x82DE3EA8, 0x82E7B344), replay = ImageValue(0x82DE3F90, 0x82E7B43C);
    if (!supported || character > UINT32_MAX - offset || !Readable(character + offset, 1)) return;
    const bool solo = Readable(coop, 4) && !Word(base, coop) && Readable(replay, 4) &&
        Word(base, replay) != 2 && Word(base, replay) != 4 && OfflineProfile();
    auto& flags = base[character + offset];
    const auto next = agent.Update(character, flags, solo ? requested : 0);
    if (flags != next) {
        flags = next;
        LOGR("Agent cheats: offline=%d requested=%02X granted=%02X", solo, requested, agent.granted);
    }
}

// Final native angles, after controller acceleration and camera-mode calculations.
// Positive native turn is left; positive pitch is up. Raw mouse X/Y are right/down.
// Keep the original tuning limits and the final native yaw setter / pitch-inhibit branch.
void Apply(PPCContext& ctx, const uint8_t* base, unsigned yaw, unsigned inhibit, unsigned owner, unsigned pitch = 31) {
    const uint32_t character = ActiveCharacter(base, uint32_t(ctx.r[owner]));
    if (!character || (base[character + ImageValue(0x1551, 0xD91)] & 0x10)) return;
    vehicle_filter = {};
    crackdown::MarkGameplayInput(false);
    if (crackdown::SynchronizedLook(base)) return;
    const auto delta = crackdown::ConsumeMouseLook();
    if ((!delta.x && !delta.y) || !base) return;
    if (delta.x && std::isfinite(delta.x) && std::isfinite(ctx.f[yaw]) &&
        Readable(ImageValue(0x82BAE744, 0x82C3F034), 4) && Readable(ImageValue(0x82BAE764, 0x82C3F054), 4)) {
        const float lower = Float(base, ImageValue(0x82BAE744, 0x82C3F034)), period = Float(base, ImageValue(0x82BAE764, 0x82C3F054));
        if (std::isfinite(lower) && std::isfinite(period) && period > 0) {
            double value = std::fmod(ctx.f[yaw] - double(delta.x) - lower, double(period));
            if (value < 0) value += period;
            float rounded = float(value + lower);
            if (rounded >= double(lower) + period) rounded = lower;
            ctx.f[yaw] = rounded;
        }
    }
    if (delta.y && std::isfinite(delta.y) && std::isfinite(ctx.f[pitch]) && !(uint32_t(ctx.r[inhibit]) & 255) &&
        Readable(ImageValue(0x82DE258C, 0x82E799DC), 4)) {
        const uint32_t tuning = Word(base, ImageValue(0x82DE258C, 0x82E799DC));
        if (tuning && tuning <= UINT32_MAX - 0x58 && Readable(tuning + 0x50, 8)) {
            const float lower = Float(base, tuning + 0x50), upper = Float(base, tuning + 0x54);
            if (std::isfinite(lower) && std::isfinite(upper) && lower <= upper)
                ctx.f[pitch] = float(std::clamp(ctx.f[pitch] - double(delta.y), double(lower), double(upper)));
        }
    }
}
}  // namespace mouse_camera

// In co-op the game exchanges pad actions before simulating both players.
// Applying a local camera delta afterwards changes movement on just one peer.
bool crackdown::SynchronizedLook(const uint8_t* base) {
    return base && mouse_camera::Readable(ImageValue(0x82DE3EA8, 0x82E7B344), 4) && mouse_camera::Word(base, ImageValue(0x82DE3EA8, 0x82E7B344));
}

void ApplyMouseCameraModern(PPCContext& ctx, uint8_t* base) {
    if (crackdown::tu6) mouse_camera::Apply(ctx, base, 22, 19, 27, 30);
    else mouse_camera::Apply(ctx, base, 25, 18, 28);
}
void ApplyMouseCameraClassic(PPCContext& ctx, uint8_t* base) { mouse_camera::Apply(ctx, base, 28, ImageValue(20, 21), 27); }

void UpdateGameplayInputContext(PPCContext& ctx, uint8_t* base) {
    const uint32_t character = mouse_camera::ActiveCharacter(base, uint32_t(ctx.r[27]));
    if (!character) {
        if (uint32_t(ctx.r[27]) == mouse_camera::vehicle_filter.key.player) mouse_camera::vehicle_filter = {};
        return;
    }
    mouse_camera::UpdateAgentCheats(base, character);
    // The original update selects the vehicle path with bit0x10. Its input routine824F7B58
    // requires bit0x08 as well before reading accelerate/brake; passengers are not drivers.
    const bool driving = (base[character + ImageValue(0x1551, 0xD91)] & 0x18) == 0x18;
    if (!driving) mouse_camera::vehicle_filter = {};
    crackdown::MarkGameplayInput(driving);
}

PPC_EXTERN_FUNC(__imp__sub_824F8A78);
PPC_FUNC(sub_824F8A78) {
    using namespace mouse_camera;
    const uint32_t player = uint32_t(ctx.r[3]);
    const uint32_t character = ActiveCharacter(base, player);
    uint32_t vehicle = 0, camera = 0;
    float yaw = 0, pitch = 0;
    crackdown::MouseLook delta;
    bool valid = false, auto_center = true;
    if (character && (base[character + ImageValue(0x1551, 0xD91)] & 0x18) == 0x18 &&
        player <= UINT32_MAX - ImageValue(0x1640, 0x1E84) && Readable(player + ImageValue(0x1490, 0x16F8), ImageValue(0x1B0, 0x78C)) &&
        Readable(character + ImageValue(0x15CC, 0xE04), 4)) {
        vehicle = Word(base, character + ImageValue(0x15CC, 0xE04));
        camera = Word(base, player + ImageValue(0x163C, 0x1E80));
        if (vehicle && camera && !(camera & 3) && camera <= UINT32_MAX - ImageValue(0x17A4, 0x17C4) &&
            Readable(camera + ImageValue(0x17A0, 0x17C0), 4)) {
            yaw = Float(base, player + ImageValue(0x14A0, 0x1708));
            // TU6 uses +170C as a recentering rate (8255B8B0), not an angle.
            pitch = Float(base, player + ImageValue(0x14A4, 0x16F8));
            crackdown::MarkGameplayInput(true);
            if (!crackdown::SynchronizedLook(base)) {
                delta = crackdown::ConsumeMouseLook();
                const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                const auto preferences = crackdown::GetInputPreferences();
                auto_center = preferences.vehicle_auto_center;
                delta = SmoothVehicleMouse({player, character, vehicle, camera}, delta, ctx.f[1], now,
                    preferences.mouse_look && crackdown::MouseButtonsAllowed() &&
                    crackdown::pc_prompts.load(std::memory_order_relaxed));
                valid = true;
            }
        }
    }
    if (!valid && vehicle_filter.key.player == player) vehicle_filter = {};

    __imp__sub_824F8A78(ctx, base);

    if (!valid) return;
    if (ActiveCharacter(base, player) != character ||
        !Readable(player + ImageValue(0x1490, 0x16F8), ImageValue(0x1B0, 0x78C)) || !Readable(character + ImageValue(0x15CC, 0xE04), 4) ||
        !Readable(camera + ImageValue(0x17A0, 0x17C0), 4) ||
        (base[character + ImageValue(0x1551, 0xD91)] & 0x18) != 0x18 ||
        Word(base, character + ImageValue(0x15CC, 0xE04)) != vehicle || Word(base, player + ImageValue(0x163C, 0x1E80)) != camera ||
        !Readable(ImageValue(0x82DE258C, 0x82E799DC), 4)) { vehicle_filter = {}; return; }
    if (auto_center) vehicle_filter.x.hold = vehicle_filter.y.hold = false;
    const bool manual_yaw = delta.x || vehicle_filter.x.hold;
    const bool manual_pitch = delta.y || vehicle_filter.y.hold;
    if (!manual_yaw && !manual_pitch) return;
    const uint32_t tuning = Word(base, ImageValue(0x82DE258C, 0x82E799DC));
    if (!tuning || tuning > UINT32_MAX - 0x6C || !Readable(tuning + 0x5C, 16)) { vehicle_filter = {}; return; }

    // Preserve only the axes the driver has moved. Use the pre-update relative
    // angles so steering still turns the camera with the vehicle.
    const float yaw_limit = Float(base, tuning + 0x5C) * 2.0f;
    if (manual_yaw && std::isfinite(delta.x) && std::isfinite(yaw) &&
        std::isfinite(yaw_limit) && yaw_limit > 0) {
        const float value = float(std::clamp(double(yaw) - delta.x, -double(yaw_limit), double(yaw_limit)));
        StoreFloat(base, player + ImageValue(0x14A0, 0x1708), value);
        StoreFloat(base, camera + ImageValue(0x17A0, 0x17C0), value);
        vehicle_filter.x.hold = !auto_center;
    } else if (manual_yaw) vehicle_filter.x = {};
    // 824F8EFC negates the positive axis before 8F20/24's interpolation: its upper
    // endpoint is mirrored around +64, rather than the raw +68 tuning field.
    const float lower = Float(base, tuning + 0x60), neutral = Float(base, tuning + 0x64);
    const float upper = std::fma(-1.0f, Float(base, tuning + 0x68) - neutral, neutral);
    if (manual_pitch && std::isfinite(delta.y) && std::isfinite(pitch) &&
        std::isfinite(lower) && std::isfinite(neutral) && std::isfinite(upper) && lower <= neutral && neutral <= upper) {
        const float value = float(std::clamp(double(pitch) - delta.y, double(lower), double(upper)));
        if (!crackdown::tu6) StoreFloat(base, player + 0x14A4, value);
        StoreFloat(base, player + ImageValue(0x1490, 0x16F8), value);
        vehicle_filter.y.hold = !auto_center;
    } else if (manual_pitch) vehicle_filter.y = {};
}
