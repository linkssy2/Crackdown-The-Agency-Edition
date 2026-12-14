#include <imgui.h>
#include "settings_menu.h"
#include "rexliveless.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include "app/host_events.h"
#endif
#include "input.h"
#include "menu_mouse.h"
#include "mouse_input.h"
#include "app/app.h"

namespace crackdown {
void SettingsWindow(void* window) {
    if (ImGui::GetCurrentContext()) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    InitializePcInput(window);
}
bool SettingsMessage(void* window, uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result) {
    std::lock_guard lock(app::UiLock());
    // ImGui has already seen the Guide hotkey. Keep F10 out of the system menu.
    if (key == VK_F10 && (message == WM_KEYDOWN || message == WM_KEYUP ||
                          message == WM_SYSKEYDOWN || message == WM_SYSKEYUP)) {
        if (result) *result = 0;
        return true;
    }
    if (MouseInputMessage(message,key,flags,result)) return true;
    if (PcSettingsMessage(window,message,key,flags,result)) return true;
    if (NativeMenuMouseMessage(window,message,key,flags)) { if (result) *result=0; return true; }
    return KeyboardMessage(window,message,key,flags,result);
}
void UpdatePcInterface(double fps) {
    UpdatePcSettings();
    DrawGuide();
    if (!gShowFps) return;
    auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x-12,12},ImGuiCond_Always,{1,0});
    ImGui::SetNextWindowBgAlpha(.7f);
    ImGui::Begin("Frame rate",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|
                 ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
    ImGui::Text("%.1f FPS",fps); ImGui::End();
}
}
