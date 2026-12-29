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
#include "input.h"
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <imgui.h>
#include "mouse_input.h"
#include "input_bindings.h"
#include "pc_prompts.h"
#include "agency_cursor.h"
#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "core/hitch_timing.h"

namespace crackdown {
uint64_t InputTicks() {
#ifdef _WIN32
    return GetTickCount64();
#else
    return app::HostTicks();
#endif
}
namespace {
constexpr uintptr_t kMouseTimer = 0xCD02;
std::atomic<bool> native_menu{true};
std::atomic<uint64_t> camera_tick{0};
uint64_t gameplay_tick = 0;
bool driving_context = false;
#ifdef _WIN32
HWND window = nullptr;
bool registered = false;
#else
app::HostWindow window = nullptr;
#endif
bool ready = false, active = false;
float pending_x = 0, pending_y = 0;
void ReleaseMouse() {
#ifdef _WIN32
    if (active) ClipCursor(nullptr);
#endif
    active = false; pending_x = pending_y = 0;
}
bool WindowAvailable() {
#ifdef _WIN32
    return window && GetForegroundWindow() == window && !IsIconic(window) && IsWindowVisible(window);
#else
    return window && app::FocusedWindow() == window && !app::Minimized(window) && app::Visible(window);
#endif
}
bool WindowFocused() { return WindowAvailable() && !input::Captured(); }
bool Fresh(uint64_t tick) {
    uint64_t timeout = 150;
#ifndef _WIN32
    // Keep the normal timeout above 13 FPS. Menus and focus loss still release immediately.
    timeout = std::clamp<uint64_t>(2 * app::lastFrameMs.load(std::memory_order_relaxed), timeout, 750);
#endif
    return tick && InputTicks() - tick < timeout;
}
bool HideCursor() { return WindowFocused() && !native_menu.load(); }
bool GameplayContext() { return HideCursor() && Fresh(gameplay_tick); }
bool Eligible() { return ready && GameplayContext() && Fresh(camera_tick.load()) && GetInputPreferences().mouse_look; }
void RefreshCursor(bool hidden) {
#ifdef _WIN32
    POINT point{}; RECT client{};
    if (!window || !GetCursorPos(&point)) return;
    const auto hovered = WindowFromPoint(point);
    if (hovered != window && !IsChild(window, hovered)) return;
    if (ScreenToClient(window, &point) && GetClientRect(window, &client) && PtInRect(&client, point))
        AgencyCursorMessage(WM_SETCURSOR, HTCLIENT, nullptr, hidden);
#else
    AgencyCursorMessage(WM_SETCURSOR, HTCLIENT, nullptr, hidden);
#endif
}
void TraceContext() {
    if (!hitch::enabled && !diag::Enabled()) return;
    const bool gameplay = Fresh(gameplay_tick), camera = Fresh(camera_tick.load());
    const bool focused = WindowAvailable();
    const bool captured = input::Captured(), menu = native_menu.load();
    hitch::SetContext(focused && !captured && !menu && gameplay && camera, driving_context);
    if (!diag::Enabled()) return;
    const bool look = GetInputPreferences().mouse_look;
    const unsigned state = unsigned(focused) | unsigned(captured) << 1 | unsigned(menu) << 2 |
        unsigned(gameplay) << 3 | unsigned(camera) << 4 | unsigned(driving_context) << 5 |
        unsigned(ready) << 6 | unsigned(look) << 7 | unsigned(active) << 8;
    static unsigned previous = UINT32_MAX, count = 0;
    if (state != previous && count < 128) {
        LOGR("input-context #%u: focus=%d menu=%d captured=%d gameplay=%d camera=%d driver=%d raw=%d look=%d confined=%d",
             ++count, focused, menu, captured, gameplay, camera, driving_context, ready, look, active);
        previous = state;
    }
}
#ifndef _WIN32
// Guest threads can clear active and pending motion, but SDL capture must
// be changed by the event thread, also on focus loss and shutdown.
void SetRelativeMode(bool enabled) {
    if (!window) return;
    if (SDL_GetWindowRelativeMouseMode(window) != enabled &&
        !SDL_SetWindowRelativeMouseMode(window, enabled)) {
        static bool logged = false;
        if (!logged) LOGE("input: SDL relative mode unavailable: %s", SDL_GetError());
        logged = true;
        ReleaseMouse();
        return;
    }
    if (enabled) active = true;
    else ReleaseMouse();
}
#endif
void UpdateCapture() {
#ifdef _WIN32
    RefreshCursor(HideCursor());
    if (!Eligible()) { ReleaseMouse(); return; }
    RECT client{};
    if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0) { ReleaseMouse(); return; }
    POINT corners[] = {{client.left,client.top},{client.right,client.bottom}};
    if (!ClientToScreen(window, &corners[0]) || !ClientToScreen(window, &corners[1])) { ReleaseMouse(); return; }
    const RECT clip{corners[0].x,corners[0].y,corners[1].x,corners[1].y};
    if (!ClipCursor(&clip)) { ReleaseMouse(); return; }
    active = true; SetCursor(nullptr);
#else
    SetRelativeMode(Eligible());
    RefreshCursor(HideCursor());
#endif
}
}
void InitializePcInput(void* hwnd) {
    std::lock_guard lock(app::UiLock());
    // Both pad families use the title's native controller prompts until keyboard or mouse input.
    const auto* pad = std::getenv("RECOMPLAUNCHER_PAD");
    if (app::ManagedLaunch() && pad && (std::string_view(pad) == "xbox" || std::string_view(pad) == "playstation"))
        pc_prompts.store(false, std::memory_order_relaxed);
    window = static_cast<decltype(window)>(hwnd);
    InitializeAgencyCursor();
#ifdef _WIN32
    RAWINPUTDEVICE device{0x01,0x02,0,window};
    registered = RegisterRawInputDevices(&device,1,sizeof(device)) != FALSE;
    ready = registered;
    if (!SetTimer(window,kMouseTimer,20,nullptr)) ready = false;
#else
    InitializeInputKeyNames();
    ready = window != nullptr;
#endif
    LOGR("input: raw mouse %s",ready ? "ready" : "unavailable; keyboard/controller retained");
}
void SetMouseMenuVisible(bool visible) {
    std::lock_guard lock(app::UiLock());
    native_menu.store(visible);
    if (visible) {
        hitch::SetContext(false, false);
        ReleaseMouse();
    }
}
bool MouseMenuVisible() { return native_menu.load(); }
bool MouseButtonsAllowed() { std::lock_guard lock(app::UiLock()); return GameplayContext(); }
bool GameplayInputActive() { std::lock_guard lock(app::UiLock()); return GameplayContext(); }
bool VehicleInputActive() { std::lock_guard lock(app::UiLock()); return GameplayContext() && driving_context; }
void MarkGameplayInput(bool driving) {
    std::lock_guard lock(app::UiLock());
    if (driving_context != driving) { ReleaseMouse(); camera_tick.store(0); }
    driving_context = driving; gameplay_tick = InputTicks();
}
MouseLook ConsumeMouseLook() {
    std::lock_guard lock(app::UiLock());
    camera_tick.store(InputTicks());
    const auto preferences = GetInputPreferences();
    const MouseLook result = active && Eligible() ?
        MouseLook{pending_x * preferences.mouse_sensitivity,
                  pending_y * preferences.mouse_sensitivity * (preferences.invert_y ? -1.f : 1.f)} : MouseLook{};
    pending_x = pending_y = 0;
    return result;
}
bool MouseInputMessage(uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result) {
    std::lock_guard lock(app::UiLock());
    if (message == WM_TIMER && key == kMouseTimer) {
        UpdateCapture(); TraceContext(); if (result) *result = 0; return true;
    }
    if (message == WM_KILLFOCUS || (message == WM_ACTIVATEAPP && !key) ||
        (message == WM_ACTIVATE && LOWORD(key) == WA_INACTIVE)) {
#ifndef _WIN32
        SetRelativeMode(false);
#endif
        ReleaseMouse(); RefreshCursor(false); TraceContext();
    }
    if (message == WM_DESTROY) {
        hitch::SetContext(false, false);
        ReleaseMouse();
#ifdef _WIN32
        KillTimer(window,kMouseTimer);
        if (registered) { RAWINPUTDEVICE device{0x01,0x02,RIDEV_REMOVE,nullptr}; RegisterRawInputDevices(&device,1,sizeof(device)); }
        registered = false;
#else
        SetRelativeMode(false);
#endif
        ready = false; window = nullptr; camera_tick.store(0); gameplay_tick = 0;
        driving_context = false; DestroyAgencyCursor();
    }
    if (!pc_prompts.load(std::memory_order_relaxed) &&
        (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MOUSEWHEEL ||
         message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN ||
         (message == WM_KEYDOWN && !(uintptr_t(flags) & (uintptr_t(1)<<30)))) && WindowFocused()) NotePcInput();
    if (AgencyCursorMessage(message,flags,result,HideCursor())) return true;
    if (message != WM_INPUT) return false;
#ifdef _WIN32
    RAWINPUT raw{}; UINT size = sizeof(raw);
    const UINT read = GetRawInputData(reinterpret_cast<HRAWINPUT>(flags),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
    if (read == UINT(-1) || read < sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) ||
        raw.header.dwType != RIM_TYPEMOUSE || (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return false;
    const float dx = float(raw.data.mouse.lLastX), dy = float(raw.data.mouse.lLastY);
#else
    // The SDL event pump passes a borrowed pair only for this callback.
    const auto* delta = reinterpret_cast<const float*>(flags);
    if (!delta || !std::isfinite(delta[0]) || !std::isfinite(delta[1])) return false;
    const float dx = delta[0], dy = delta[1];
#endif
    if ((dx || dy) && !pc_prompts.load(std::memory_order_relaxed) && WindowFocused()) NotePcInput();
    if (!active || !Eligible()) return false;
    pending_x = std::clamp(pending_x + dx, -100000.f,100000.f);
    pending_y = std::clamp(pending_y + dy, -100000.f,100000.f);
    return false;  // DefWindowProc performs foreground raw-input cleanup.
}
}
