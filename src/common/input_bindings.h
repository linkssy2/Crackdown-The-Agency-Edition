#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <string>
#include "core/input.h"

namespace crackdown {
struct BindingInfo { const char* name; const char* key; uint32_t initial; uint16_t button; };
inline constexpr BindingInfo kBindings[] = {
    {"Pause / Menu", "start", 0x0D, input::kStart}, {"Jump / Handbrake", "a", 0x20, input::kA},
    {"Kick / Horn", "b", 'F', input::kB}, {"Swap / Hold to equip", "x", 'Q', input::kX},
    {"Interact / Hold to pick up", "y", 'E', input::kY},
    {"City map", "back", 'T', input::kBack}, {"Reload / Previous track", "left_shoulder", 'R', input::kLeftShoulder},
    {"Grenade / Next track", "right_shoulder", 'G', input::kRightShoulder},
    {"Crouch / Steady aim", "left_click", 'Z', input::kLeftThumb}, {"Jump / Look behind", "right_click", 'C', input::kRightThumb},
    {"D-pad up", "dpad_up", 0x26, input::kDpadUp}, {"D-pad down", "dpad_down", 0x28, input::kDpadDown},
    {"D-pad left", "dpad_left", 0x25, input::kDpadLeft}, {"D-pad right", "dpad_right", 0x27, input::kDpadRight},
    {"Move forward / Accelerate", "forward", 'W', 0}, {"Move backward / Brake", "backward", 'S', 0},
    {"Move left", "left", 'A', 0}, {"Move right", "right", 'D', 0},
    {"Look up", "look_up", 'I', 0}, {"Look down", "look_down", 'K', 0},
    {"Look left", "look_left", 'J', 0}, {"Look right", "look_right", 'L', 0},
    {"Target lock / Brake", "left_trigger", 0x02, 0}, {"Fire / Accelerate", "right_trigger", 0x01, 0},
};
struct InputPreferences {
    std::array<uint32_t, std::size(kBindings)> keys{};
    bool vibration = true;
    bool mouse_look = true, invert_y = false;
    float mouse_sensitivity = .002f;
    bool vehicle_auto_center = false;
    int controller_sensitivity = 100;  // right stick, percent
    int left_stick_deadzone = -1, right_stick_deadzone = -1;  // -1 preserves the native thresholds
    bool operator==(const InputPreferences&) const = default;
};
constexpr InputPreferences DefaultInputPreferences() {
    InputPreferences result;
    for (size_t i = 0; i < result.keys.size(); ++i) result.keys[i] = kBindings[i].initial;
    return result;
}
constexpr bool BindableKey(uint32_t key) {
    return key <= 6 || (key >= 8 && key <= 254 && key != 0x1B && key != 0x72 && key != 0x79 &&
                       key != 0x5B && key != 0x5C && key != 0x12 && key != 0xA4 && key != 0xA5);
}
inline bool ValidateInput(const InputPreferences& value, std::string* error = nullptr) {
    if (value.controller_sensitivity < 25 || value.controller_sensitivity > 200 ||
        value.left_stick_deadzone < -1 || value.left_stick_deadzone > 50 ||
        value.right_stick_deadzone < -1 || value.right_stick_deadzone > 50) {
        if (error) *error = "Controller sensitivity or dead zone is outside its supported range.";
        return false;
    }
    if (!std::isfinite(value.mouse_sensitivity) || value.mouse_sensitivity < .0001f || value.mouse_sensitivity > .02f) {
        if (error) *error = "Mouse sensitivity is outside its supported range.";
        return false;
    }
    for (size_t i = 0; i < value.keys.size(); ++i) {
        if (!BindableKey(value.keys[i])) {
            if (error) *error = "That key is reserved for the game window or PC settings.";
            return false;
        }
        for (size_t j = 0; j < i; ++j) if (value.keys[i] && value.keys[i] == value.keys[j]) {
            if (error) *error = std::string("That key is already assigned to ") + kBindings[j].name + ".";
            return false;
        }
    }
    return true;
}
// The title removes a fixed dead zone from each axis before quantizing.
// Encode the requested response back into that range so it is applied once.
inline int16_t ControllerAxis(int16_t value, int native, int percent, int sensitivity = 100) {
    if (percent == -1 && sensitivity == 100) return value;
    const int full = value < 0 ? 32768 : 32767;
    const int cutoff = percent < 0 ? native : (full * percent + 50) / 100;
    const int magnitude = std::abs(int(value));
    if (magnitude <= cutoff || magnitude <= 1) return 0;  // SDL flips a centered Y to -1.
    const float fraction = float(magnitude - cutoff) / (full - cutoff) * (sensitivity * .01f);
    const int output = fraction >= 1.f ? full : native + int((full - native) * fraction + .5f);
    return int16_t(value < 0 ? -output : output);
}
constexpr uint16_t KeyboardButtons(const InputPreferences& value, uint32_t key) {
    uint16_t buttons = 0;
    for (size_t i = 0; i < value.keys.size(); ++i) if (key && value.keys[i] == key) buttons |= kBindings[i].button;
    return buttons;
}
inline void MergeHeldKeys(uint32_t held, input::Pad& pad, bool on_foot = false) {
    for (size_t i = 0; i < std::size(kBindings); ++i) if (held & (1u << i)) pad.buttons |= kBindings[i].button;
    auto axis = [&](int16_t original, int negative, int positive, int low = -32767, int high = 32767) {
        const bool n = (held & (1u << negative)) != 0, p = (held & (1u << positive)) != 0;
        return n == p ? original : int16_t(p ? high : low);
    };
    // The game removes 7849 from each axis before quantizing to 127.
    // A keyboard diagonal needs 90 per axis after that transformation.
    const unsigned horizontal = (held >> 16) & 3, vertical = (held >> 14) & 3;
    const bool diagonal = on_foot && (horizontal == 1 || horizontal == 2) && (vertical == 1 || vertical == 2);
    const int low = diagonal ? -25600 : on_foot ? -32768 : -32767, high = diagonal ? 25600 : 32767;
    pad.lx = axis(pad.lx, 16, 17, low, high); pad.ly = axis(pad.ly, 15, 14, low, high);
    pad.rx = axis(pad.rx, 20, 21); pad.ry = axis(pad.ry, 19, 18);
    if (held & (1u << 22)) pad.left_trigger = 255;
    if (held & (1u << 23)) pad.right_trigger = 255;
}
InputPreferences GetInputPreferences();
bool SetInputPreferences(const InputPreferences& value, std::string* error = nullptr);
void LoadInputPreferences(const void* table);
void SaveInputPreferences(void* table);
std::string InputKeyName(uint32_t key);
void ConfigureRumble(int port, uint16_t& left, uint16_t& right);
}  // namespace crackdown
