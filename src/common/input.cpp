#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include "app/host_window.h"
#endif

#include <imgui.h>
#include <toml++/toml.hpp>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <mutex>

#include "input.h"
#include "input_bindings.h"
#include "pc_prompts.h"
#include "mouse_input.h"
#include "pad_script.h"
#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/memory.h"

namespace crackdown {
namespace {

// Window messages and controller polls share app::UiLock().
uint16_t g_pressed = 0;
uint16_t g_mouse_pressed = 0;
uint16_t g_held = 0;
uint32_t g_trigger_taps = 0;
uint32_t g_mouse_trigger_taps = 0;
bool g_keyboard_aim = false;
int g_keyboard_aim_port = -1;
std::array<uint16_t, 256> g_down_buttons{};
#ifndef _WIN32
// SDL delivers transitions on the window thread. Movement and trigger keys
// have no button mask, so keep their held state independently for pad polls.
std::array<bool, 256> g_down_keys{};
std::array<std::string, 256> g_key_names{};
#endif
InputPreferences g_preferences = DefaultInputPreferences();
PadScript g_pad_script;

// On foot the native B timers receive credit for the time spent waiting
// for a hold. Never send Y before the key is known to be a tap.
std::atomic<int> g_pickup_port{-1};
struct FootInput {
    bool down = false, delivered = false;
    uint64_t since = 0;
    uint16_t pending = 0;
    int wheel = 0, steps = 0;
    bool release = false;

    void Interact(bool pressed, uint64_t now) {
        if (pressed == down) return;
        down = pressed;
        if (pressed) { since = now; delivered = false; }
        else if (!delivered) pending = now - since < 250 ? input::kY : input::kB;
    }
    void Scroll(int delta) {
        constexpr int units_per_step = 120;  // Win32 and translated SDL wheel units
        wheel += delta;
        steps = std::min(4, steps + std::abs(wheel / units_per_step));
        wheel %= units_per_step;
    }
    uint16_t Poll(uint64_t now, bool consume, bool swapping) {
        uint16_t buttons = pending;
        if (down && now - since >= 250) {
            buttons = input::kB;
            if (consume) delivered = true;
        }
        if (consume) pending = 0;
        // Each scroll step must be a separate short press and release.
        if (!swapping && !release && steps) {
            buttons |= input::kX;
            if (consume) { --steps; release = true; }
        } else if (consume) release = swapping;
        return buttons;
    }
};
FootInput g_foot;

bool PadScriptEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("XEX_PAD_SCRIPT");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return enabled;
}
void CancelPadScript() {
    if (g_pad_script.Cancel()) LOGR("pad script: cancelled");
}
void ArmPadScript() {
    std::array<char, PadScript::kMaxBytes + 1> text{};
    std::ifstream file(app::StorageDir() / "pad-script.txt", std::ios::binary);
    if (file) file.read(text.data(), text.size());
    const auto size = file.gcount();
    if (!file.bad() && file.eof() && size > 0 && size <= PadScript::kMaxBytes &&
        g_pad_script.Arm({text.data(), size_t(size)}, InputTicks(), input::KeyboardPort())) {
        LOGR("pad script: armed %zu steps / %u ms", g_pad_script.Steps(), g_pad_script.Duration());
    } else {
        CancelPadScript();
        LOGR("pad script: missing, oversized or invalid pad-script.txt");
    }
}

void ClearKeyLatches() {
    CancelPadScript();
    g_foot = {};
    g_pickup_port.store(-1, std::memory_order_relaxed);
    g_pressed = g_mouse_pressed = g_held = 0;
    g_trigger_taps = g_mouse_trigger_taps = 0;
    g_keyboard_aim = false; g_keyboard_aim_port = -1;
    g_down_buttons.fill(0);
#ifndef _WIN32
    g_down_keys.fill(false);
#endif
    input::ClearKeyboardPad();
}
void UpdateHeldButtons() {
    uint16_t held = 0;
    for (const auto buttons : g_down_buttons) held |= buttons;
    if (held != g_held) {
        g_held = held;
        input::NoteKeyboardPadButtons(input::KeyboardPort(), g_held);
    }
}
void DropMouseLatches() {
    g_mouse_pressed = 0; g_mouse_trigger_taps = 0;
    if (g_preferences.keys[22] <= 6) g_keyboard_aim = false;
    for (size_t key = 1; key <= 6; ++key) g_down_buttons[key] = 0;
#ifndef _WIN32
    std::fill_n(g_down_keys.begin() + 1, 6, false);
#endif
    UpdateHeldButtons();
}

bool KeyboardAllowed() {
    if (input::Captured()) return false;
#ifdef _WIN32
    const auto window = static_cast<HWND>(app::Window());
    if (!window || GetForegroundWindow() != window || IsIconic(window) || !IsWindowVisible(window)) return false;
#else
    const auto window = static_cast<app::HostWindow>(app::Window());
    if (!window || app::FocusedWindow() != window || app::Minimized(window) || !app::Visible(window)) return false;
#endif
    if (ImGui::GetCurrentContext()) {
        const auto& io = ImGui::GetIO();
        if (io.WantCaptureKeyboard || io.WantTextInput) return false;
    }
    return true;
}

uint16_t KeyboardButton(int key) { return KeyboardButtons(g_preferences, uint32_t(key)); }

void MergeCoopLook(input::Pad& pad, MouseLook look) {
    // 8241324C/8241328C and 82412DE0 remove 8689 before quantizing the
    // right stick to 127 steps. Give deliberate stick or IJKL input priority.
    constexpr int deadzone = 8689;
    if (std::abs(int(pad.rx)) > deadzone || std::abs(int(pad.ry)) > deadzone) return;
    auto axis = [](int16_t original, float motion) {
        if (!motion || !std::isfinite(motion)) return original;
        constexpr float full_turn = .125f;  // radians per pad sample at full stick
        const int steps = std::clamp(int(std::round(std::min(std::abs(motion) / full_turn, 1.f) * 127)), 1, 127);
        // Center the quantized bins. 8240B3E8 biases by +.5 before truncation.
        if (steps == 127) return int16_t(motion < 0 ? -32768 : 32767);
        const int value = deadzone + (2 * steps + 1) * (32767 - deadzone) / (2 * 127);
        return int16_t(motion < 0 ? -value : value);
    };
    pad.rx = axis(pad.rx, look.x);
    pad.ry = axis(pad.ry, -look.y);
}

constexpr int16_t KeyboardAxis(int16_t controller, bool negative, bool positive) {
    return negative == positive ? controller : positive ? 32767 : -32767;
}

static_assert((KeyboardButtons(DefaultInputPreferences(), VK_RETURN) | KeyboardButtons(DefaultInputPreferences(), VK_SPACE) | KeyboardButtons(DefaultInputPreferences(), 'F')) ==
              (input::kStart | input::kA | input::kB));
static_assert(KeyboardButtons(DefaultInputPreferences(), 'W') == 0 && KeyboardButtons(DefaultInputPreferences(), VK_F10) == 0);
static_assert(KeyboardAxis(123, false, false) == 123 && KeyboardAxis(123, true, true) == 123);
static_assert(KeyboardAxis(0, true, false) == -32767 && KeyboardAxis(0, false, true) == 32767);

}  // namespace

bool KeyboardMessage(void*, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    // Only the opt-in route observes raw mouse activity; ordinary input is unchanged.
    if (msg == WM_INPUT && PadScriptEnabled()) {
        std::lock_guard lock(app::UiLock());
        CancelPadScript();
        return false;
    }
    const bool mouse_down = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN;
    const bool mouse_up = msg == WM_LBUTTONUP || msg == WM_RBUTTONUP || msg == WM_MBUTTONUP || msg == WM_XBUTTONUP;
    uint32_t key = uint32_t(wp);
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) key = VK_LBUTTON;
    else if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) key = VK_RBUTTON;
    else if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP) key = VK_MBUTTON;
    else if (mouse_down || mouse_up) key = HIWORD(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
    const bool lost_focus = msg == WM_KILLFOCUS || (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) ||
                            (msg == WM_ACTIVATEAPP && !wp);
    const bool key_down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || mouse_down;
    if (!lost_focus && !key_down && !mouse_up && msg != WM_KEYUP && msg != WM_SYSKEYUP && msg != WM_MOUSEWHEEL) return false;
    std::lock_guard lock(app::UiLock());
    if (lost_focus || input::KeyboardPort() < 0 || !KeyboardAllowed()) {
        ClearKeyLatches();
    } else {
        const bool on_foot = GameplayInputActive() && !VehicleInputActive();
        if (!on_foot) g_foot = {};
        if (msg == WM_MOUSEWHEEL) {
            if (!on_foot || (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse)) return false;
            CancelPadScript();
            NotePcInput();
            g_foot.Scroll(int16_t(HIWORD(wp)));
            if (result) *result = 0;
            return true;
        }
        if (key == VK_F9 && PadScriptEnabled()) {
            if (key_down && !(uintptr_t(lp) & (uintptr_t(1) << 30))) {
                if (g_pad_script.Active()) CancelPadScript();
                else if (GameplayInputActive()) ArmPadScript();
            }
            if (result) *result = 0;
            return true;
        }
        if (key_down) {
            CancelPadScript();
            if (mouse_down || !(uintptr_t(lp) & (uintptr_t(1) << 30))) NotePcInput();
        }
        const bool mouse_allowed = MouseButtonsAllowed();
        if (!mouse_allowed) DropMouseLatches();
        if (key >= g_down_buttons.size() || (mouse_down && !mouse_allowed)) return false;
#ifndef _WIN32
        g_down_keys[key] = key_down;
#endif
        if (on_foot && key && key == g_preferences.keys[4] && !g_down_buttons[key]) {
            if (!key_down || mouse_down || !(uintptr_t(lp) & (uintptr_t(1) << 30)))
                g_foot.Interact(key_down, InputTicks());
            return false;
        }
        // XUI reads the keystroke queue from UpdateHeldButtons. Putting Back
        // in GetState as well arms the gameplay kick timer across unpause.
        const bool menu_back = MouseMenuVisible() && (key == VK_ESCAPE ||
            (key == VK_BACK && std::find(g_preferences.keys.begin(), g_preferences.keys.end(), VK_BACK) == g_preferences.keys.end()));
        const uint16_t button = key_down && !g_down_buttons[key] ?
            (menu_back ? input::kB : key == VK_ESCAPE ? input::kStart : KeyboardButton(int(key))) : g_down_buttons[key];
        if (key_down) {
            g_down_buttons[key] = button;
            if (mouse_down || !(uintptr_t(lp) & (uintptr_t(1) << 30))) {
                if (!menu_back) (mouse_down ? g_mouse_pressed : g_pressed) |= button;
                for (size_t i = 22; i < g_preferences.keys.size(); ++i)
                    if (g_preferences.keys[i] == key) (mouse_down ? g_mouse_trigger_taps : g_trigger_taps) |= 1u << i;
            }
        } else g_down_buttons[key] = 0;
        UpdateHeldButtons();
    }
    return false;
}

void KeyboardPad(int port, input::Pad& pad, bool consume) {
    const bool keyboard = port == input::KeyboardPort();
    if (port < 0 || (!keyboard && !(consume && pad.connected))) return;
    std::lock_guard lock(app::UiLock());
    // PollPhysical and navigation events keep raw axes. Only scale gameplay
    // reports here, before a keyboard, mouse or scripted input can be merged.
    const auto& prefs = g_preferences;
    if (consume && pad.connected && (prefs.controller_sensitivity != 100 ||
        prefs.left_stick_deadzone != -1 || prefs.right_stick_deadzone != -1) && GameplayInputActive()) {
        pad.lx = ControllerAxis(pad.lx, 7849, prefs.left_stick_deadzone);
        pad.ly = ControllerAxis(pad.ly, 7849, prefs.left_stick_deadzone);
        pad.rx = ControllerAxis(pad.rx, 8689, prefs.right_stick_deadzone, prefs.controller_sensitivity);
        pad.ry = ControllerAxis(pad.ry, 8689, prefs.right_stick_deadzone, prefs.controller_sensitivity);
    }
    if (!keyboard) return;
    static input::Pad last_physical;
    if (!KeyboardAllowed()) {
        last_physical = {};
        ClearKeyLatches();
        return;
    }
    if (consume) NotePromptPad(pad, last_physical);
    // Ignore small controller noise, but always return real input on intervention.
    const bool physical = pad.buttons || pad.left_trigger > 20 || pad.right_trigger > 20 ||
        std::abs(int(pad.lx)) > 8000 || std::abs(int(pad.ly)) > 8000 ||
        std::abs(int(pad.rx)) > 8000 || std::abs(int(pad.ry)) > 8000;
    const bool pending = g_pressed || g_mouse_pressed || g_held;
    const bool mouse_allowed = MouseButtonsAllowed();
    const bool driving = VehicleInputActive();
    const bool on_foot = mouse_allowed && !driving;
    if (!on_foot) g_foot = {};
    if (!mouse_allowed) DropMouseLatches();
    // Connectivity/capability/rumble probes must not steal a tap before GetState.
    pad.buttons |= g_pressed | g_mouse_pressed;
    if (consume) g_pressed = g_mouse_pressed = 0;
#ifdef _WIN32
    auto held = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
#else
    auto held = [](uint32_t key) { return key < g_down_keys.size() && g_down_keys[key]; };
#endif
    uint32_t keys = g_trigger_taps | g_mouse_trigger_taps;
    if (consume) g_trigger_taps = g_mouse_trigger_taps = 0;
    for (size_t i = 0; i < g_preferences.keys.size(); ++i)
        if (g_preferences.keys[i] && !(PadScriptEnabled() && g_preferences.keys[i] == VK_F9) &&
            (g_preferences.keys[i] > 6 || mouse_allowed) && held(g_preferences.keys[i])) keys |= 1u << i;
    if (consume) {
        g_keyboard_aim_port = port;
        g_keyboard_aim = (keys & (1u << 22)) && GameplayInputActive() && !VehicleInputActive() &&
                         (g_preferences.keys[22] > 6 || mouse_allowed);
    }
    // An asynchronous key state must never bypass the tap/hold decision.
    if (on_foot || !g_down_buttons[g_preferences.keys[4]]) keys &= ~(1u << 4);
    MergeHeldKeys(keys, pad, on_foot);
    if (consume && mouse_allowed && SynchronizedLook(mem::Base()))
        MergeCoopLook(pad, ConsumeMouseLook());
    const uint16_t gesture = on_foot ? g_foot.Poll(InputTicks(), consume, (pad.buttons & input::kX) != 0) : 0;
    if (consume) {
        const bool pickup = (gesture & input::kB) && !(pad.buttons & input::kB);
        g_pickup_port.store(pickup ? port : -1, std::memory_order_relaxed);
    }
    pad.buttons |= gesture;
    if (driving) {
        if (keys & (1u << 14)) pad.right_trigger = 255;
        if (keys & (1u << 15)) pad.left_trigger = 255;
    }
    if (g_pad_script.Active()) {
        const auto event = g_pad_script.Apply(InputTicks(), port, consume, GameplayInputActive(),
                                             physical || pending || keys != 0, pad);
        if (event == PadScript::Event::Started) LOGR("pad script: started on port %d", port);
        else if (event == PadScript::Event::Completed) LOGR("pad script: completed");
        else if (event == PadScript::Event::Cancelled) LOGR("pad script: cancelled");
    }
}

int KeyboardPickupPort() { return g_pickup_port.load(std::memory_order_relaxed); }

bool KeyboardAimActive(int user) {
    std::lock_guard lock(app::UiLock());
    if (g_keyboard_aim_port < 0 || g_keyboard_aim_port != input::KeyboardPort() || !KeyboardAllowed() ||
        !GameplayInputActive() || VehicleInputActive() ||
        (g_preferences.keys[22] <= 6 && !MouseButtonsAllowed())) {
        g_keyboard_aim = false; g_keyboard_aim_port = -1;
    }
    return g_keyboard_aim && (user == -1 || user == g_keyboard_aim_port);
}

bool KeyboardPointing(int user) {
    std::lock_guard lock(app::UiLock());
    return user >= 0 && user == g_keyboard_aim_port && user == input::KeyboardPort() &&
           pc_prompts.load(std::memory_order_relaxed) && !g_keyboard_aim && !g_pad_script.Active() &&
           KeyboardAllowed() && GameplayInputActive() && !VehicleInputActive() && MouseButtonsAllowed();
}

InputPreferences GetInputPreferences() { std::lock_guard lock(app::UiLock()); return g_preferences; }
bool SetInputPreferences(const InputPreferences& value, std::string* error) {
    if (!ValidateInput(value, error)) return false;
    std::lock_guard lock(app::UiLock());
    g_preferences = value; ClearKeyLatches();
    return true;
}
void LoadInputPreferences(const void* table) {
    const auto& t = *static_cast<const toml::table*>(table);
    auto value = DefaultInputPreferences();
    for (size_t i = 0; i < value.keys.size(); ++i) value.keys[i] = t["controls"][kBindings[i].key].value_or(value.keys[i]);
    // Old portable settings serialized every default. Migrate the original
    // group together once, leaving custom assignments and other keys alone.
    if (!t["controls"]["binding_version"] && value.keys[3] == 'R' && value.keys[4] == 'F' &&
        value.keys[6] == 'Q' && value.keys[7] == 'E') {
        auto migrated = value;
        for (unsigned i : {3, 4, 6, 7}) migrated.keys[i] = kBindings[i].initial;
        if (migrated.keys[2] == VK_BACK) migrated.keys[2] = kBindings[2].initial;
        if (ValidateInput(migrated)) value = migrated;
    }
    value.vibration = t["controls"]["vibration"].value_or(true);
    value.mouse_look = t["controls"]["mouse_look"].value_or(true);
    value.invert_y = t["controls"]["invert_y"].value_or(false);
    value.mouse_sensitivity = t["controls"]["mouse_sensitivity"].value_or(.002f);
    value.vehicle_auto_center = t["controls"]["vehicle_auto_center"].value_or(false);
    value.controller_sensitivity = t["controls"]["controller_sensitivity"].value_or(value.controller_sensitivity);
    value.left_stick_deadzone = t["controls"]["left_stick_deadzone"].value_or(value.left_stick_deadzone);
    value.right_stick_deadzone = t["controls"]["right_stick_deadzone"].value_or(value.right_stick_deadzone);
    std::string error;
    if (!SetInputPreferences(value, &error)) LOGE("controls: using defaults: %s", error.c_str());
}
void SaveInputPreferences(void* table) {
    auto& t = *static_cast<toml::table*>(table);
    toml::table controls;
    const auto value = GetInputPreferences();
    controls.insert("binding_version", 2);
    for (size_t i = 0; i < value.keys.size(); ++i) controls.insert(kBindings[i].key, int64_t(value.keys[i]));
    controls.insert("vibration", value.vibration);
    controls.insert("mouse_look", value.mouse_look);
    controls.insert("invert_y", value.invert_y);
    controls.insert("mouse_sensitivity", value.mouse_sensitivity);
    controls.insert("vehicle_auto_center", value.vehicle_auto_center);
    controls.insert("controller_sensitivity", value.controller_sensitivity);
    controls.insert("left_stick_deadzone", value.left_stick_deadzone);
    controls.insert("right_stick_deadzone", value.right_stick_deadzone);
    t.insert_or_assign("controls", std::move(controls));
}
#ifndef _WIN32
void InitializeInputKeyNames() {
    // SDL key names must be read on the window thread. HUD prompts and PC
    // settings query these labels from guest and render threads.
    for (int i = 0; i < SDL_SCANCODE_COUNT; ++i) {
        const auto code = SDL_GetKeyFromScancode(SDL_Scancode(i), SDL_KMOD_NONE, true);
        const auto key = app::HostKey(code);
        if (key && key < g_key_names.size() && g_key_names[key].empty())
            g_key_names[key] = SDL_GetKeyName(code);
    }
}
#endif
std::string InputKeyName(uint32_t key) {
    if (!key) return "Unbound";
    if (key == VK_LBUTTON) return "Mouse left";
    if (key == VK_RBUTTON) return "Mouse right";
    if (key == VK_MBUTTON) return "Mouse middle";
    if (key == VK_XBUTTON1) return "Mouse 4";
    if (key == VK_XBUTTON2) return "Mouse 5";
#ifdef _WIN32
    char name[64]{};
    UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    if (key >= VK_PRIOR && key <= VK_DOWN) scan |= 0x100;
    if (GetKeyNameTextA(LONG(scan << 16), name, 64)) return name;
#else
    if (key < g_key_names.size() && !g_key_names[key].empty()) return g_key_names[key];
#endif
    return "Key " + std::to_string(key);
}
void ConfigureRumble(int, uint16_t& left, uint16_t& right) {
    std::lock_guard lock(app::UiLock());
    if (!g_preferences.vibration || input::Captured()) left = right = 0;
}

}  // namespace crackdown
