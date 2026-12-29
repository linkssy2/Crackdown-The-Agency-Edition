#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include "app/host_window.h"
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <vector>
#include "pc_settings.h"
#include "input_bindings.h"
#include "pc_prompts.h"
#include "frame_rate.h"
#include "graphics_quality.h"
#include "app/app.h"
#include "audio/xaudio2.h"
#include "core/input.h"
#include "core/log.h"
#ifdef _WIN32
#include "gpu/backend.h"
#endif

namespace crackdown {
bool gShowFps = false;
namespace {
constexpr uintptr_t kDisplayTimer = 0xCD01;
// Menu grouping is independent of the persisted binding indices and input bits.
constexpr std::array<size_t, std::size(kBindings)> kControlRows = {
    14,15,16,17, 1,2,3,4, 22,23,6,7, 18,19,20,21, 0,5,8,9, 10,11,12,13
};
constexpr int kFirstBindingRow = 8;
constexpr int kStickDeadZones[] = {-1,0,2,5,10,15,20,25,30,35,40,45,50};
static_assert(std::size(kControlRows) + kFirstBindingRow == std::tuple_size_v<decltype(PcOptionsSnapshot::input_rows)>);
std::atomic<bool> captured{false};
bool opened = false, preview = false, draft_fps = false, previous_fps = false;
bool renderer_edited = false, published_preview = false;
bool wait_for_apply_release = false;
bool window_focused = true, paging_armed = false, show_page_buttons = false;
int page = 0, subpage = 0, binding = -1;
uint64_t preview_deadline = 0;
app::Settings draft, previous;
GraphicsQuality draft_quality, previous_quality;
InputPreferences controls, previous_controls;
std::vector<app::Mode> resolutions;
std::string status;
#ifdef _WIN32
HWND window = nullptr;
uint64_t PreviewTicks() { return GetTickCount64(); }
void StopDisplayTimer() { KillTimer(window, kDisplayTimer); }
#else
bool host_input_held = false;
uint64_t PreviewTicks() { return app::HostTicks(); }
void StopDisplayTimer() {}  // The SDL event loop sends a periodic recovery tick.
#endif
struct Request { enum Kind { Open, Close, Action, ControlRow, FovTick, FovStep } kind; int value; uint64_t session = 0; };
std::mutex mailbox;
std::deque<Request> requests;
PcOptionsSnapshot snapshot;
bool force_publication = false;
uint64_t next_session = 0, current_session = 0;

bool DisplayChanged(const app::Settings& a, const app::Settings& b) {
    return a.display_mode != b.display_mode || a.width != b.width || a.height != b.height ||
           a.aspect_ratio != b.aspect_ratio;
}
#ifdef _WIN32
app::Renderer SelectedRenderer() {
    return renderer_edited ? draft.renderer : app::Get().renderer;
}
bool Available(app::Renderer r) {
    return r == app::Get().renderer || (gpu::Renderer(r) == r && gpu::Supported(r));
}
bool SwitchingRenderer() {
    return preview && renderer_edited && gpu::ActiveRenderer() != draft.renderer;
}
#else
constexpr app::Renderer SelectedRenderer() { return app::Renderer::Vulkan; }
constexpr bool Available(app::Renderer r) { return r == app::Renderer::Vulkan; }
constexpr bool SwitchingRenderer() { return false; }
#endif
void WriteSettings(const app::Settings& value, const InputPreferences& input, bool fps,
                   const GraphicsQuality& quality) {
    // A renderer fallback or port reassignment may occur while the menu is open.
    // Apply only the fields exposed here, preserving runtime-owned settings.
    auto& current = app::Get();
    current.display_mode = value.display_mode;
    current.width = value.width; current.height = value.height;
    current.aspect_ratio = value.aspect_ratio;
    current.fov_percent = value.fov_percent;
    active_fov_percent.store(current.fov_percent, std::memory_order_relaxed);
    current.render_percent = value.render_percent;
    current.aniso = value.aniso; current.msaa = value.msaa;
    current.vsync = value.vsync; current.fps_cap = value.fps_cap;
    current.hdr = value.hdr;
    current.pause_on_focus_loss = value.pause_on_focus_loss;
    current.custom_textures = value.custom_textures;
    current.audio_output = value.audio_output;
    SetInputPreferences(input);
    gShowFps = fps;
    ApplyGraphicsQuality(quality);
    SetFrameRateLimit(current.fps_cap);
    audio::SetOutputMode(value.audio_output);
}
void RestorePrevious() {
    auto& current = app::Get();
    const bool display = DisplayChanged(current, previous);
    // The SDK may already have recovered to a different working renderer.
    if (renderer_edited && current.renderer == draft.renderer) current.renderer = previous.renderer;
    WriteSettings(previous, previous_controls, previous_fps, previous_quality);
    if (display) app::ApplyDisplay();
}
void Revert() {
    if (!preview) return;
    preview = false;
    StopDisplayTimer();
    RestorePrevious();
    renderer_edited = false;
    draft = previous; controls = previous_controls; draft_fps = previous_fps; draft_quality = previous_quality;
    status = "Display changes reverted.";
    if (app::SetSaveDeferred(false)) {
        std::string error;
        if (!app::Save(&error)) status += " " + error;
    }
}
void Close() {
    Revert();
    opened = false; binding = -1;
    // Keep input captured until the closing key/controller button is released.
    captured = true;
}
void Persist() {
    if (SwitchingRenderer()) return;
    preview = false; StopDisplayTimer();
    const bool pending = app::SetSaveDeferred(false);
    std::string error;
    if (app::Save(&error, renderer_edited)) {
        renderer_edited = false;
        status = "Settings saved.";
        if (previous.hdr != draft.hdr) status += " Restart to apply HDR.";
        // The saloon and van meshes come from an archive mounted only at startup.
        const auto max_traffic = [](const GraphicsQuality& q) { return q.distant_cars == 2 && q.view_distance == 2; };
        if (!CityDetailExperiment() && max_traffic(previous_quality) != max_traffic(saved_quality))
            status += " Restart to update distant saloons and vans.";
        LOGR("PC settings: saved");
    } else {
        RestorePrevious();
        status = error + " Previous settings restored. Retry Apply when ready.";
        // A failed Keep must still attempt the queued runtime fallback save with
        // restored display settings, never with the unconfirmed preview.
        if (pending && !app::Save(&error)) status += " " + error;
    }
}
void Apply() {
    if (!ValidateInput(controls, &status)) return;
    previous = app::Get(); previous_controls = GetInputPreferences(); previous_fps = gShowFps;
    previous_quality = saved_quality;
    const bool display = DisplayChanged(draft, previous);
    if (renderer_edited && !Available(draft.renderer)) {
        status = "This renderer is unavailable. Choose another.";
        return;
    }
    renderer_edited = renderer_edited && draft.renderer != previous.renderer;
    if (display || renderer_edited) app::SetSaveDeferred(true);
    if (renderer_edited) app::Get().renderer = draft.renderer;
    WriteSettings(draft, controls, draft_fps, draft_quality);
    if (display || renderer_edited) {
        preview = true; preview_deadline = PreviewTicks() + 15000;
        // Apply becomes Keep on the same focused button. A held across
        // the mode switch must not confirm a screen the player cannot see.
        wait_for_apply_release = (input::PollPhysical(0).buttons & input::kA) != 0;
#ifdef _WIN32
        if (!SetTimer(window, kDisplayTimer, 200, nullptr)) {
            Revert(); status = "Could not start display recovery. Previous settings restored."; return;
        }
#endif
        if (display) app::ApplyDisplay();
    } else Persist();
}
void EnumerateResolutions() {
    resolutions = {{0,0}};
#ifdef _WIN32
    MONITORINFOEXW monitor{}; monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
        DEVMODEW mode{}; mode.dmSize = sizeof(mode);
        for (DWORD index = 0; EnumDisplaySettingsW(monitor.szDevice, index, &mode); ++index) {
            if (mode.dmPelsWidth < 640 || mode.dmPelsHeight < 480) continue;
            if (std::none_of(resolutions.begin(), resolutions.end(), [&](auto r) {
                    return r.width == mode.dmPelsWidth && r.height == mode.dmPelsHeight; }))
                resolutions.push_back({mode.dmPelsWidth, mode.dmPelsHeight});
        }
    }
#else
    for (const auto mode : app::HostDisplayModes()) resolutions.push_back(mode);
#endif
    // Windowed sizes need not be physical monitor modes. Keep custom sizes selectable.
    for (auto size : {app::Mode{1280,720}, app::Mode{1600,900}, app::Mode{1920,1080},
                      app::Mode{2560,1440}, app::Mode{3840,2160}, app::Mode{draft.width,draft.height}}) {
        if (size.width && size.height && std::none_of(resolutions.begin(), resolutions.end(), [size](auto r) {
                return r.width == size.width && r.height == size.height; })) resolutions.push_back(size);
    }
    std::sort(resolutions.begin()+1, resolutions.end(), [](auto a, auto b) {
        return a.width == b.width ? a.height < b.height : a.width < b.width;
    });
}
void Open(int selected) {
    Revert();
    renderer_edited = false;
    draft = app::Get(); controls = GetInputPreferences(); draft_fps = gShowFps;
    draft_quality = saved_quality;
    opened = true; binding = -1; captured = false;
    paging_armed = false;
    page = std::clamp(selected, 0, 2); subpage = 0; status.clear();
#ifdef _WIN32
    window = static_cast<HWND>(app::Window());
#endif
    EnumerateResolutions();
}
int Pages() { return page == 0 ? 6 : 1; }
bool ViewPage() { return opened && page == 0 && subpage == 5; }
template<class T, size_t N> void Cycle(T& value, const T (&values)[N]) {
    auto found = std::find(std::begin(values), std::end(values), value);
    value = found == std::end(values) || ++found == std::end(values) ? values[0] : *found;
}
std::string OnOff(bool value) { return value ? "On" : "Off"; }
std::string DistantDetail(uint32_t level) {
    if (CityDetailExperiment()) return "City test";
    return level == 2 ? "Max" : level == 1 ? "Extended" : "Original";
}
std::string Resolution(app::Mode mode) {
    return mode.width ? std::to_string(mode.width) + " x " + std::to_string(mode.height) : "Desktop";
}
std::string RowText(int row) {
    if (page == 0) {
        switch (subpage * 4 + row) {
        case 0: return std::string("Display: ") + (draft.display_mode == app::DisplayMode::Fullscreen ? "Fullscreen" :
                     draft.display_mode == app::DisplayMode::Windowed ? "Windowed" : "Borderless");
        case 1: return "Resolution: " + Resolution({draft.width,draft.height});
        case 2: return "Render scale: " + std::to_string(draft.render_percent) + "%";
        case 3: return "Filtering: " + (draft.aniso ? std::to_string(draft.aniso) + "x" : "Game default");
        case 4: return "Anti-aliasing: " + (draft.msaa ? std::to_string(draft.msaa) + "x" : "Off");
        case 5: return "Vertical sync: " + OnOff(draft.vsync);
        case 6:
            if (!draft.fps_cap) return "Frame limit: Unlimited";
            if (draft.fps_cap == app::kFpsCapRefresh) return "Frame limit: Display refresh";
            return "Frame limit: " + std::to_string(draft.fps_cap);
        case 7: return "Show frame rate: " + OnOff(draft_fps);
        case 8: return "Pause on focus loss: " + OnOff(draft.pause_on_focus_loss);
        case 9: return "Custom textures: " + OnOff(draft.custom_textures);
        case 10: return "HD UI: " + OnOff(draft_quality.hd_ui);
        case 11: return std::string("Renderer: ") + app::RendererName(SelectedRenderer());
        case 12: return "Distant Terrain: " + DistantDetail(draft_quality.distant_terrain);
        case 13: return "Distant Cars: " + DistantDetail(draft_quality.distant_cars);
        case 14: return "Distant NPCs: " + DistantDetail(draft_quality.distant_npcs);
        case 15:
            if (CityDetailExperiment()) return "View distance: City test";
            return std::string("View distance: ") +
            (draft_quality.view_distance == 2 ? "Max" : draft_quality.view_distance == 1 ? "1.5x" : "Original");
        case 16: return "Shadow resolution: " + (draft_quality.shadow_resolution ?
                std::to_string(draft_quality.shadow_resolution) : std::string("Automatic"));
        case 17: return std::string("Texture sharpness: ") + (draft_quality.texture_sharpness == 1 ?
            "Sharper" : draft_quality.texture_sharpness == 2 ? "Softer" : "Original");
        case 18: return "HDR output: " + OnOff(draft.hdr);
        case 20:
            switch (draft.aspect_ratio) {
            case app::AspectRatio::Display: return "Aspect ratio: Match display";
            case app::AspectRatio::Ratio21x9: return "Aspect ratio: 21:9";
            case app::AspectRatio::Ratio32x9: return "Aspect ratio: 32:9";
            default: return "Aspect ratio: Original 16:9";
            }
        case 21: return "Field of view: " + std::to_string(draft.fov_percent) + "%";
        case 22: return " "; // The host draws the ticks and thumb inside this native focus target.
        case 23: return "Reset field of view";
        }
    } else if (page == 1 && row == 0) {
        constexpr const char* outputs[] = {"Automatic","Stereo","5.1 surround","Mono","7.1 surround"};
        return std::string("Speaker output: ") + outputs[draft.audio_output < std::size(outputs) ? draft.audio_output : audio::kOutputAuto];
    }
    return {};
}
std::string InputRowText(size_t row) {
    if (row >= kFirstBindingRow) {
        const size_t index = kControlRows[row - kFirstBindingRow];
        return std::string(kBindings[index].name) + ": " +
            (binding == int(index) ? "Press a key..." : InputKeyName(controls.keys[index]));
    }
    switch (row) {
    case 0: return "Raw mouse look: " + OnOff(controls.mouse_look);
    case 1: return "Invert mouse Y: " + OnOff(controls.invert_y);
    case 2: { char value[48]; std::snprintf(value,sizeof(value),"Mouse sensitivity: %.2fx",controls.mouse_sensitivity * 500.f); return value; }
    case 3: return "Controller vibration: " + OnOff(controls.vibration);
    case 4: return "Vehicle camera auto-center: " + OnOff(controls.vehicle_auto_center);
    case 5: return "Controller sensitivity: " + std::to_string(controls.controller_sensitivity) + "%";
    default: {
        const int zone = row == 6 ? controls.left_stick_deadzone : controls.right_stick_deadzone;
        return std::string(row == 6 ? "Left stick dead zone: " : "Right stick dead zone: ") +
               (zone == -1 ? "Original" : std::to_string(zone) + "%");
    }
    }
}
void ChangeInputRow(int row) {
    if (!opened || page != 2 || preview || binding >= 0 || captured ||
        row < 0 || row >= int(std::tuple_size_v<decltype(PcOptionsSnapshot::input_rows)>)) return;
    if (row >= kFirstBindingRow) { binding = int(kControlRows[size_t(row - kFirstBindingRow)]); captured = true; }
    else switch (row) {
        case 0: controls.mouse_look = !controls.mouse_look; break;
        case 1: controls.invert_y = !controls.invert_y; break;
        case 2: Cycle(controls.mouse_sensitivity,{.0001f,.00025f,.0005f,.001f,.0015f,.002f,.003f,.004f,.006f,.008f,.012f,.016f,.02f}); break;
        case 3: controls.vibration = !controls.vibration; break;
        case 4: controls.vehicle_auto_center = !controls.vehicle_auto_center; break;
        case 5: Cycle(controls.controller_sensitivity,{25,50,75,90,100,110,125,150,175,200}); break;
        case 6: Cycle(controls.left_stick_deadzone,kStickDeadZones); break;
        case 7: Cycle(controls.right_stick_deadzone,kStickDeadZones); break;
    }
    status = binding >= 0 ? "Press a key or mouse button. Esc or gamepad B cancels. Delete clears." : "Select Apply to save changes.";
}
void ChangeRow(int row) {
    if (page == 0) {
        switch (subpage * 4 + row) {
        case 0: Cycle(draft.display_mode,{app::DisplayMode::Fullscreen,app::DisplayMode::Borderless,app::DisplayMode::Windowed}); break;
        case 1: {
            auto found = std::find_if(resolutions.begin(),resolutions.end(),[](auto r) { return r.width == draft.width && r.height == draft.height; });
            if (found == resolutions.end() || ++found == resolutions.end()) found = resolutions.begin();
            if (found != resolutions.end()) { draft.width = found->width; draft.height = found->height; }
            break;
        }
        case 2: Cycle(draft.render_percent,{50u,75u,100u,125u,150u,175u,200u}); break;
        case 3: Cycle(draft.aniso,{0u,2u,4u,8u,16u}); break;
        case 4: Cycle(draft.msaa,{0u,2u,4u,8u}); break;
        case 5: draft.vsync = !draft.vsync; break;
        case 6: Cycle(draft.fps_cap,{30u,60u,120u,app::kFpsCapRefresh,0u}); break;
        case 7: draft_fps = !draft_fps; break;
        case 8: draft.pause_on_focus_loss = !draft.pause_on_focus_loss; break;
        case 9: draft.custom_textures = !draft.custom_textures; break;
        case 10:
            draft_quality.hd_ui = !draft_quality.hd_ui; break;
        case 11: {
#ifdef _WIN32
            constexpr app::Renderer choices[] = {app::Renderer::D3D12, app::Renderer::D3D11, app::Renderer::Vulkan};
            const auto selected = SelectedRenderer();
            draft.renderer = selected;
            do { Cycle(draft.renderer, choices); } while (!Available(draft.renderer));
            renderer_edited = draft.renderer != app::Get().renderer;
            status = selected == draft.renderer ? "No other supported renderer." :
                renderer_edited ? "Select Apply to preview this renderer for 15 seconds." : "Current renderer selected.";
#endif
            return;
        }
        case 12: if (!CityDetailExperiment()) Cycle(draft_quality.distant_terrain,{0u,1u,2u}); break;
        case 13: if (!CityDetailExperiment()) Cycle(draft_quality.distant_cars,{0u,2u}); break;
        case 14: if (!CityDetailExperiment()) Cycle(draft_quality.distant_npcs,{0u,2u}); break;
        case 15: if (!CityDetailExperiment()) Cycle(draft_quality.view_distance,{0u,1u,2u}); break;
        case 16:
            Cycle(draft_quality.shadow_resolution,{0u,512u,1024u,2048u,4096u});
            break;
        case 17: Cycle(draft_quality.texture_sharpness,{0u,1u,2u}); break;
        case 18: draft.hdr = !draft.hdr; status = "Apply and restart. Unsupported displays use SDR."; return;
        case 20:
            Cycle(draft.aspect_ratio, {app::AspectRatio::Original, app::AspectRatio::Display,
                                       app::AspectRatio::Ratio21x9, app::AspectRatio::Ratio32x9});
            status = "Apply to preview the aspect ratio for 15 seconds.";
            return;
        case 21: case 22:
            draft.fov_percent = draft.fov_percent >= kFovMin + kFovStep * kFovSteps ?
                kFovMin : draft.fov_percent + kFovStep;
            break;
        case 23: draft.fov_percent = app::Settings{}.fov_percent; break;
        }
    } else if (page == 1 && row == 0) {
        Cycle(draft.audio_output,{audio::kOutputAuto, audio::kOutputStereo, audio::kOutputSurround,
                                  audio::kOutputSurround71, audio::kOutputMono});
        return;
    }
    status = "Select Apply to save changes.";
    if (page == 0 && subpage * 4 + row == 6)
        status = "Apply changes the frame limit while you play.";
}
void ResetCategory() {
    const app::Settings defaults;
    if (page == 0) {
        draft.renderer = Available(defaults.renderer) ? defaults.renderer : app::Get().renderer;
        renderer_edited = draft.renderer != app::Get().renderer;
        draft.display_mode = defaults.display_mode; draft.width = defaults.width; draft.height = defaults.height;
        draft.aspect_ratio = defaults.aspect_ratio; draft.fov_percent = defaults.fov_percent;
        draft.render_percent = defaults.render_percent; draft.aniso = defaults.aniso; draft.msaa = defaults.msaa;
        draft.vsync = defaults.vsync; draft.fps_cap = defaults.fps_cap; draft_fps = false;
        draft.hdr = defaults.hdr;
        draft.pause_on_focus_loss = defaults.pause_on_focus_loss; draft.custom_textures = defaults.custom_textures;
        draft_quality = {};
    } else if (page == 1) draft.audio_output = defaults.audio_output;
    else if (page == 2) controls = DefaultInputPreferences();
    status = "Defaults selected for this category. Apply to save.";
}
void Act(PcOptionCommand command) {
    if (!opened || binding >= 0 || captured) return;
    // Apply and Keep share a button. Ignore clicks queued before its meaning changed.
    if (preview != published_preview &&
        (command == PcOptionCommand::Apply || command == PcOptionCommand::Reset)) return;
    if (preview) {
        if (command == PcOptionCommand::Apply && !wait_for_apply_release) Persist();
        if (command == PcOptionCommand::Reset) Revert();
        return;
    }
    status.clear();
    if (command >= PcOptionCommand::Row0 && command <= PcOptionCommand::Row3) ChangeRow(int(command)-int(PcOptionCommand::Row0));
    else if (command == PcOptionCommand::Previous) subpage = (subpage + Pages() - 1) % Pages();
    else if (command == PcOptionCommand::Next) subpage = (subpage + 1) % Pages();
    else if (command == PcOptionCommand::Apply) Apply();
    else if (command == PcOptionCommand::Defaults || (command == PcOptionCommand::Reset && page == 2)) ResetCategory();
    else if (command == PcOptionCommand::Reset) {
        renderer_edited = false;
        draft = app::Get(); controls = GetInputPreferences(); draft_fps = gShowFps;
        draft_quality = saved_quality;
        status = "Unapplied changes discarded.";
    }
}
void Publish() {
    published_preview = preview;
    PcOptionsSnapshot next;
    next.active = opened;
    next.session = current_session;
    next.category = opened ? page : -1;
    if (ViewPage()) next.fov_percent = draft.fov_percent;
    next.controls[0] = {page == 0 ? "Page " + std::to_string(subpage+1) + " of " + std::to_string(Pages()) :
        page == 2 ? "Mouse, keyboard and controller" : "",false};
    if (page == 0 && show_page_buttons)
        next.controls[0].text = "LB Previous    " + next.controls[0].text + "    RB Next";
    for (int row = 0; row < 4; ++row) {
        auto text = RowText(row);
        bool supported = true;
#ifndef _WIN32
        if (page == 0 && subpage == 2 && row == 3) supported = false;  // Vulkan is fixed.
#endif
        next.controls[row+1] = {text,supported && !text.empty() && !preview && binding<0};
    }
    next.controls[5] = {"Previous",Pages()>1 && !preview && binding<0};
    next.controls[6] = {"Next",Pages()>1 && !preview && binding<0};
    next.controls[7] = {preview ? "Keep" : "Apply",binding<0 && !SwitchingRenderer()};
    next.controls[8] = {preview ? "Revert" : page == 2 ? "Defaults" : "Discard",binding<0};
    for (size_t row = 0; row < next.input_rows.size(); ++row)
        next.input_rows[row] = {page == 2 ? InputRowText(row) : "",opened && page == 2 && !preview && binding < 0};
    next.status = status;
    if (SwitchingRenderer()) {
        next.status = std::string("Switching to ") + app::RendererName(draft.renderer) + "...";
    } else if (preview) {
        const auto now = PreviewTicks();
        next.status = "Keep display changes? Reverting in " + std::to_string(now < preview_deadline ? (preview_deadline-now+999)/1000 : 0) + " seconds.";
    } else if (next.status.empty()) {
        if (page == 0 && subpage == 2) next.status = "HD UI sharpens menus, text and the map at higher resolutions.";
        else if (page == 0 && subpage == 3) next.status = "Set distant detail separately for scenery, cars and people.";
        else if (page == 0 && subpage == 4) next.status = "HDR requires a compatible display and a restart.";
        else if (ViewPage()) next.status = "Drag the slider or use Left and Right. 100% keeps the original gameplay view.";
        else if (page == 0) next.status = "Display refresh follows the monitor showing the game.";
        else if (page == 1) {
            if (draft.audio_output == audio::kOutputAuto)
                next.status = "Automatic uses the best supported\noutput (7.1, 5.1 or stereo).";
            else if (draft.audio_output == audio::kOutputSurround71)
                next.status = "7.1 shares 5.1 surround channels\nacross side and rear speakers.\nFalls back to 5.1 or stereo.";
            else next.status = "Select Apply to save changes.";
        }
        else if (page == 2) next.status =
            "D-pad moves. A selects. Apply saves changes. B or Back discards unsaved changes.";
    }
    std::lock_guard lock(mailbox);
    if (force_publication || snapshot.session != next.session || snapshot.category != next.category ||
        snapshot.active != next.active || snapshot.fov_percent != next.fov_percent ||
        snapshot.controls != next.controls || snapshot.input_rows != next.input_rows ||
        snapshot.status != next.status) {
        next.revision = snapshot.revision+1; snapshot = std::move(next);
    }
    force_publication = false;
}
uint64_t Enqueue(Request request) {
    std::lock_guard lock(mailbox);
    if (requests.size() >= 64) {
        // Drop repeated actions only; closing must still cancel a display preview.
        if (request.kind == Request::Action || request.kind == Request::ControlRow) return 0;
        requests.clear();
    }
    if (request.kind == Request::Open) request.session = ++next_session;
    requests.push_back(request);
    return request.session;
}
void SetBinding(uint32_t key) {
    auto next = controls;
    next.keys[binding] = key;
    if (ValidateInput(next,&status)) { controls = next; binding = -1; status = "Binding changed. Apply to save."; }
}
void CancelBinding() {
    binding = -1;
    status = "Binding unchanged.";
}
} // namespace
uint64_t OpenPcSettings(int category) { return category >= 0 && category < 3 ? Enqueue({Request::Open,category}) : 0; }
void ClosePcSettings(int category) { Enqueue({Request::Close,category}); }
void QueuePcOption(PcOptionCommand command) { if (int(command)>=0 && int(command)<10) Enqueue({Request::Action,int(command)}); }
void QueuePcFov(int tick, bool relative) {
    if (relative ? tick == -1 || tick == 1 : tick >= 0 && tick <= kFovSteps)
        Enqueue({relative ? Request::FovStep : Request::FovTick, tick});
}
void QueuePcControlRow(int row) {
    if (row >= 0 && row < int(std::tuple_size_v<decltype(PcOptionsSnapshot::input_rows)>)) Enqueue({Request::ControlRow,row});
}
PcOptionsSnapshot ReadPcOptions() { std::lock_guard lock(mailbox); return snapshot; }
bool PcSettingsInputCaptured() { return captured.load() || guide_open.load(); }
void UpdatePcSettings() {
    std::lock_guard ui(app::UiLock());
    if (preview && renderer_edited && app::Get().renderer != draft.renderer) {
        Revert();
        status = std::string("Renderer unavailable. Using ") + app::RendererName(app::Get().renderer) + ". " + status;
    }
    if (preview && PreviewTicks() >= preview_deadline) Revert();
    std::deque<Request> pending;
    { std::lock_guard lock(mailbox); pending.swap(requests); }
    for (auto request : pending) {
        if (request.kind == Request::Open) { Open(request.value); current_session = request.session; force_publication = true; }
        else if (request.kind == Request::Close) { if (opened) Close(); force_publication = true; }
        else if (request.kind == Request::ControlRow) ChangeInputRow(request.value);
        else if (request.kind == Request::FovTick || request.kind == Request::FovStep) {
            if (!ViewPage() || preview || PcSettingsInputCaptured()) continue;
            int tick = request.value;
            if (request.kind == Request::FovStep) tick += (int(draft.fov_percent) - kFovMin) / kFovStep;
            draft.fov_percent = kFovMin + kFovStep * std::clamp(tick, 0, kFovSteps);
            status = "Select Apply to save changes.";
        }
        else Act(PcOptionCommand(request.value));
    }
    if (preview && wait_for_apply_release && !(input::PollPhysical(0).buttons & input::kA))
        wait_for_apply_release = false;
    // A shoulder held on entry, through a display preview or in the Guide
    // must be released before it can turn a Graphics page.
    show_page_buttons = false;
    if (opened && page == 0 && window_focused && !preview && !PcSettingsInputCaptured()) {
        const auto pad = input::PollPhysical(0);
        const auto shoulders = pad.buttons & (input::kLeftShoulder | input::kRightShoulder);
        // Follow the HUD's active device without disabling physical page controls.
        show_page_buttons = pad.connected &&
            (!pc_prompts.load(std::memory_order_relaxed) || input::KeyboardPort() < 0);
        if (pad.connected && paging_armed && pending.empty()) {
            if (shoulders == input::kLeftShoulder) Act(PcOptionCommand::Previous);
            if (shoulders == input::kRightShoulder) Act(PcOptionCommand::Next);
        }
        paging_armed = pad.connected && !shoulders;
    } else paging_armed = false;
    if (captured) {
        // The guest gets a neutral pad throughout a key capture. Read the
        // physical pad so B can cancel without backing out of Controls too.
        const auto pad = input::PollPhysical(0);
        if (binding >= 0 && !guide_open && (pad.buttons & (input::kB | input::kBack))) CancelBinding();
        bool held = binding >= 0 || pad.buttons || pad.left_trigger > 30 || pad.right_trigger > 30 || std::abs(int(pad.lx))>16000 ||
                    std::abs(int(pad.ly))>16000 || std::abs(int(pad.rx))>16000 || std::abs(int(pad.ry))>16000;
#ifdef _WIN32
        for (int key=1; key<256 && !held; ++key) held = (GetAsyncKeyState(key)&0x8000)!=0;
#else
        held = held || host_input_held;
#endif
        if (!held) captured = false;
    }
    Publish();
}
bool PcSettingsMessage(void*, uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result) {
    std::lock_guard ui(app::UiLock());
#ifndef _WIN32
    // Binding capture swallows these events before the normal pad adapter.
    // Poll the real device state here on the SDL thread, never from a draw.
    if (message == WM_KILLFOCUS || message == WM_DESTROY) host_input_held = false;
    else if ((message >= WM_KEYFIRST && message <= WM_KEYLAST) ||
             (message >= WM_LBUTTONDOWN && message <= WM_XBUTTONDBLCLK)) {
        int count = 0;
        const bool* keys = SDL_GetKeyboardState(&count);
        host_input_held = SDL_GetMouseState(nullptr, nullptr) || std::any_of(keys, keys + count, [](bool v) { return v; });
    }
#endif
    if (message == WM_TIMER && key == kDisplayTimer) {
        if (preview && PreviewTicks() >= preview_deadline) Revert();
        if (result) *result=0; return true;
    }
    if (message == WM_KILLFOCUS || (message == WM_ACTIVATEAPP && !key)) {
        window_focused = false; paging_armed = false;
        binding = -1; Revert();
    }
    if (message == WM_SETFOCUS || (message == WM_ACTIVATEAPP && key)) window_focused = true;
    if (message == WM_DESTROY) { Close(); captured = false; }
    if (guide_open && ((message >= WM_KEYFIRST && message <= WM_KEYLAST) ||
                       (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST))) {
        if (result) *result=0;
        return true;
    }
    if (binding >= 0) {
        if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && !(uintptr_t(flags)&(uintptr_t(1)<<30))) {
            if (key == VK_ESCAPE) CancelBinding();
            else SetBinding(key == VK_DELETE ? 0 : uint32_t(key));
            if (result) *result=0; return true;
        }
        const uint32_t mouse_key = message == WM_LBUTTONDOWN ? VK_LBUTTON : message == WM_RBUTTONDOWN ? VK_RBUTTON :
            message == WM_MBUTTONDOWN ? VK_MBUTTON : message == WM_XBUTTONDOWN ? (HIWORD(key)==XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2) : 0;
        if (mouse_key) { SetBinding(mouse_key); if (result) *result=0; return true; }
    }
    const bool key_message = message>=WM_KEYFIRST && message<=WM_KEYLAST;
    const bool mouse_button = message>=WM_LBUTTONDOWN && message<=WM_XBUTTONDBLCLK;
    if (captured && (key_message || mouse_button)) { if (result) *result=0; return true; }
    return false;
}
} // namespace crackdown
