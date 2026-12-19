#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#else
#include "app/host_window.h"
#endif
#include "rexliveless.h"
#include "app/app.h"
#include "core/input.h"
#include "gpu/backend.h"
#include "input.h"
#include "menu_mouse.h"
#include "pc_settings.h"
#include "session_profile.h"
#include <rex/ui/ui_system.h>
#include <rexglue_guide/guide.h>
#include "../../third_party/rexliveless/src/guest.h"
#include "../../third_party/rexliveless/src/input.h"
#include "../../third_party/rexliveless/src/live.h"
#include "../../third_party/rexliveless/src/live_sessions.h"

namespace crackdown {
namespace {
rex::ui::IUISystem ui;
std::atomic<bool> installed{false};
}

bool OfflineProfile() {
    // Paired System Link instances never install the Guide.
    return installed && !rexglue_guide::SignedIn(0);
}

void InitGuide(const std::filesystem::path& profile) {
    std::lock_guard lock(app::UiLock());
    if (installed) return;
    auto* atlas = ImGui::GetIO().Fonts;
    if (atlas->Fonts.empty()) atlas->AddFontDefault(); // retain the FPS overlay's font
    rexglue_guide::ConfigureFonts(atlas);
    rexglue_guide::Config config;
    config.title_name = "Crackdown";
    config.data_dir = profile / "rexliveless";
    config.sign_in_at_startup = [] { return false; };
    config.create_texture = [](uint32_t width, uint32_t height, const uint8_t* rgba) {
        return ImTextureID(gpu::CreateUiTexture(width, height, rgba));
    };
    config.destroy_texture = [](ImTextureID texture) { gpu::DestroyUiTexture(uint64_t(texture)); };
    rexglue_guide::Install(ui, std::move(config));
    rexglue_guide::guest::InstallExports();
    InstallSessionProfile();
    installed = true;
}

void DrawGuide() {
    if (!installed) return;
#ifdef _WIN32
    const auto window = static_cast<HWND>(app::Window());
    const bool focused = window && window == GetForegroundWindow() && !IsIconic(window);
    // Windows can lose an Alt release on focus changes and stall the Guide's release gate.
    auto& io = ImGui::GetIO();
    const bool left = GetAsyncKeyState(VK_LMENU) & 0x8000, right = GetAsyncKeyState(VK_RMENU) & 0x8000;
    if (!left && ImGui::IsKeyDown(ImGuiKey_LeftAlt)) io.AddKeyEvent(ImGuiKey_LeftAlt, false);
    if (!right && ImGui::IsKeyDown(ImGuiKey_RightAlt)) io.AddKeyEvent(ImGuiKey_RightAlt, false);
    if (!left && !right && io.KeyAlt) io.AddKeyEvent(ImGuiMod_Alt, false);
#else
    auto window = static_cast<app::HostWindow>(app::Window());
    const bool focused = window && window == app::FocusedWindow() && !app::Minimized(window);
#endif
    for (int port = 0; port < app::kPorts; ++port) {
        const auto pad = focused ? input::PollGuide(port) : input::Pad{};
        rexglue_guide::ObservePad(port, pad.buttons, pad.left_trigger, pad.right_trigger, pad.lx, pad.ly, 0);
    }
    ui.Draw();
    const bool held = rexglue_guide::IsOpen();
    if (guide_open.exchange(held) != held && held) {
        // Drain a partially held native menu click and gameplay latches on takeover.
        NativeMenuMouseMessage(window, WM_CANCELMODE, 0, 0);
        KeyboardMessage(window, WM_KILLFOCUS, 0, 0, nullptr);
        input::NoteKey(WM_CANCELMODE, 0, 0);
    }
}

void ShutdownGuide() {
    rexglue_guide::LiveSnapshot primary;
    {
        std::lock_guard lock(app::UiLock());
        if (!installed) return;
        installed = false;
        primary = rexglue_guide::live::Snapshot();
        rexglue_guide::Shutdown();
        guide_open = false;
    }
    // The Guide has detached its backends. Never wait on HTTP under UiLock.
    rexglue_guide::sessions::WithdrawHosted(primary);
    rexglue_guide::guest::Shutdown();
}
}
