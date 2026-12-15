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
#include <atomic>
#include <mutex>
#include "app/app.h"
#include "menu_mouse.h"
#include "mouse_input.h"
#include "settings_menu.h"

namespace crackdown {
namespace {
std::atomic<bool> visible{false};
std::mutex mutex;
MenuMouseEvents pending;
bool pressed = false;
bool NormalizePoint(const app::Viewport& ui, float x, float y, float& normalized_x, float& normalized_y) {
    if (ui.width <= 0 || ui.height <= 0) return false;
    normalized_x = (x - ui.x) / ui.width;
    normalized_y = (y - ui.y) / ui.height;
    return normalized_x >= 0 && normalized_y >= 0 && normalized_x < 1 && normalized_y < 1;
}
void Queue(MenuMouseEvent event) {
    // Coalesce motion without moving it past a click already in the queue.
    if (event.action == MenuMouseAction::Move && pending.count &&
        pending.events[pending.count - 1].action == MenuMouseAction::Move)
        pending.events[pending.count - 1] = event;
    else {
        if (pending.count == pending.events.size()) {
            // Losing an Up must never leave a guest slider drag latched.
            pending.count = 0; pending.cancel = true;
            pressed = event.action == MenuMouseAction::Down;
        }
        pending.events[pending.count++] = event;
    }
}
}

bool NativeMenuMouseVisible() { return visible.load(std::memory_order_acquire); }
void PublishNativeMenuMouse(bool value) {
    visible.store(value, std::memory_order_release);
    SetMouseMenuVisible(value);
    if (!value) {
        std::lock_guard lock(mutex);
        pending.count = 0;
        pending.cancel = true;
        pressed = false;
    }
}
MenuMouseEvents TakeNativeMenuMouse() {
    std::lock_guard lock(mutex);
    auto result = pending;
    pending.count = 0;
    pending.cancel = false;
    return result;
}
bool NativeMenuMouseMessage(void* window, uint32_t message, uintptr_t key, intptr_t flags) {
    std::lock_guard lock(mutex);
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_MOUSELEAVE ||
        PcSettingsInputCaptured() || !NativeMenuMouseVisible()) {
        pending.count = 0;
        pending.cancel = true;
        pressed = false;
        return false;
    }
    MenuMouseEvent event;
    switch (message) {
    case WM_MOUSEMOVE: event.action = MenuMouseAction::Move; break;
    case WM_LBUTTONDOWN: pressed = true; event.action = MenuMouseAction::Down; break;
    case WM_LBUTTONUP:
        if (!pressed) return true;
        pressed = false;
        event.action = MenuMouseAction::Up;
        break;
    case WM_RBUTTONDOWN: return true;
    case WM_RBUTTONUP: event.action = MenuMouseAction::Back; break;
    case WM_MOUSEWHEEL:
        event.action = MenuMouseAction::Wheel;
        event.wheel = int16_t(key >> 16);
        break;
    default: return false;
    }
#ifdef _WIN32
    auto handle = static_cast<HWND>(window);
    if (GetForegroundWindow() != handle) return true;
    RECT client{};
    POINT point{int16_t(flags), int16_t(flags >> 16)};
    if (message == WM_MOUSEWHEEL) ScreenToClient(handle, &point);
    if (!GetClientRect(handle, &client) || client.right <= 0 || client.bottom <= 0) return true;
    const float x = float(point.x), y = float(point.y);
#else
    // SDL wheel and button coordinates are both in logical client units.
    const auto handle = static_cast<app::HostWindow>(window);
    app::HostRect client{};
    if (!handle || app::FocusedWindow() != handle || !app::ClientRect(handle, &client)) return true;
    const float x = float(int16_t(flags)), y = float(int16_t(flags >> 16));
#endif
    if (!NormalizePoint(app::GuestViewport(float(client.right), float(client.bottom)), x, y, event.x, event.y)) {
        pending.count = 0; pending.cancel = true; pressed = false;
        return true;
    }
    Queue(event);
    return true;
}
}
