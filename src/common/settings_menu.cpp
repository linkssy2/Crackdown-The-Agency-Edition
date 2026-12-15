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
#include "frame_overlay.h"
#include "../../third_party/rexliveless/src/ui.h"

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
static void DrawFovSlider(uint32_t percent) {
    const auto size = ImGui::GetIO().DisplaySize;
    const auto ui = app::GuestViewport(size.x, size.y);
    if (ui.height <= 0) return;
    // pcRow2 is at (760,234) on the 1280x720 canvas. Its NineGrid face
    // occupies local Y 15..46. Keep hit-testing and drawing on the same ticks.
    const float scale = ui.height / 720.f;
    auto at = [&](float tick, float dy) {
        const float x = 760.f + kFovTrackStart + kFovTrackWidth * tick / kFovSteps;
        return ImVec2(ui.x + x * scale, ui.y + (264.5f + dy) * scale);
    };
    auto* draw = ImGui::GetBackgroundDrawList();
    constexpr ImU32 white = IM_COL32(232,247,255,255), cyan = IM_COL32(94,221,255,255);
    const float tick = (float(percent) - kFovMin) / kFovStep;
    draw->AddLine(at(0,0), at(kFovSteps,0), IM_COL32(85,133,196,255), 2.f * scale);
    if (tick > 0) draw->AddLine(at(0,0), at(tick,0), cyan, 2.f * scale);
    for (int i = 0; i <= kFovSteps; ++i) {
        const float h = i % 5 ? 4.f : 7.f;
        draw->AddLine(at(float(i),-h), at(float(i),h), white, 1.6f * scale);
    }
    const auto top = at(tick,-9);
    const ImVec2 a(top.x - 5.f * scale, top.y), b(top.x + 5.f * scale, top.y);
    draw->AddTriangleFilled(a, b, at(tick,10), IM_COL32(1,16,83,255));
    draw->AddTriangle(a, b, at(tick,10), white, 1.5f * scale);
}
void UpdatePcInterface(double fps) {
    UpdatePcSettings();
    DrawGuide();
    if (const auto percent = visible_fov_percent.load(std::memory_order_relaxed); percent && !guide_open)
        DrawFovSlider(percent);
    static FrameOverlay overlay;
    overlay.Draw(gShowFps, fps, rexglue_guide::ui::Semibold(), app::Get().fps_cap);
}
}
