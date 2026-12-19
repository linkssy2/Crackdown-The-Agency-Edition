#include "menu_functions.h"
#include "native_options.h"
#include "cpu/ppc_context.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "core/log.h"
#include "../common/pc_settings.h"
#include "../common/cheats.h"
#include "../common/rexliveless.h"
#include "../common/native_menu_assets.h"

#include <array>
#include <algorithm>
#include <bit>
#include <string_view>
#include <utility>
#include <vector>

namespace native_options {
using kernel::R32;
using kernel::W32;
constexpr std::array<std::string_view, 8> kIds = {"pcRow0", "pcRow1", "pcRow2", "pcRow3",
    "pcPrevious", "pcNext", "pcApply", "pcReset"};
thread_local bool syncing = false;
uint32_t watched_object = 0, watched_handle = 0;
int watched_category = -1;
uint32_t ready_object = 0;
uint32_t fov_label = 0, fov_slider = 0;
uint64_t requested_session = 0;
struct NavLink { uint32_t handle, offset; unsigned target; int source; };
std::vector<NavLink> nav_links;
bool nav_scanned = false;
int restore_list_selection = -1, restore_list_top = -1;
enum class ControlsFocus { None, List, Apply, Defaults };
ControlsFocus restore_controls = ControlsFocus::None;
uint32_t cheat_parent = 0, cheat_page = 0, cheat_background = 0, cheat_buttons[2]{};
int cheat_display = -1;
int Category(uint32_t id) {
    if (id == crackdown::ImageValue(0x42, 0x47)) return 0;
    if (id == crackdown::ImageValue(0x44, 0x49)) return 1;
    return id == crackdown::ImageValue(0x43, 0x48) ? 2 : -1;
}

bool Readable(uint32_t address, uint32_t size) {
    if (!address || address > UINT32_MAX - size) return false;
    for (uint64_t at = address; at < uint64_t(address) + size; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}
struct Scene {
    uint32_t manager = 0, object = 0, wrapper = 0, handle = 0, id = 0;
};
Scene TopScene() {
    Scene scene;
    scene.manager = R32(crackdown::SceneManagerSlot());
    if (!Readable(scene.manager, 0x30)) return {};
    const uint32_t begin = R32(scene.manager + 0x28), end = R32(scene.manager + 0x2C);
    if (!begin || end < begin || end - begin < 12 || (end - begin) % 12 ||
        end - begin > 12 * 128 || !Readable(end - 4, 4)) return {};
    scene.object = R32(end - 4);
    if (!Readable(scene.object, 0x88)) return {};
    scene.id = R32(scene.object + 0x80); scene.wrapper = R32(scene.object + 0x84);
    if (!Readable(scene.wrapper, 8)) return {};
    scene.handle = R32(scene.wrapper + 4);
    return scene;
}

// Private ABI frame and copied registers: original native calls may freely
// clobber volatile state without changing the intercepted ObjectProc/update.
struct Calls {
    PPCContext ctx;
    uint32_t scratch;
    explicit Calls(const PPCContext& parent) : ctx(parent), scratch(uint32_t(parent.r[1]) - 1024) {
        ctx.r[1] = scratch; W32(scratch, uint32_t(parent.r[1])); scratch += 0x60;
    }
    static bool Valid(const PPCContext& parent) {
        const uint32_t sp = uint32_t(parent.r[1]);
        return sp >= 1104 && Readable(sp - 1104, 1104);
    }
    uint32_t Invoke(uint32_t function, std::initializer_list<uint32_t> args) {
        const auto target = crackdown::MenuFunction(function);
        return target ? uint32_t(kernel::CallGuest(ctx, target, args)) : 0x80070057u;
    }
    static std::string String(uint32_t address) {
        std::string result;
        for (unsigned i = 0; i < 64; ++i) {
            if (!Readable(address, 2)) return {};
            const uint16_t c = kernel::R16(address);
            if (!c) return result;
            if (c > 127) return {};
            result += char(c); address += 2;
        }
        return {};
    }
    std::string Id(uint32_t handle) {
        W32(scratch, 0);
        if (int32_t(Invoke(0x826E1CA8, {handle, scratch})) < 0) return {};
        return String(R32(scratch));
    }
    uint32_t Text(std::string_view value) {
        // Bounded UTF-8 to guest UTF-16, including non-English Windows key names.
        const uint32_t start = scratch + 0x40;
        unsigned count = 0;
        for (size_t i = 0; i < value.size() && count < 430;) {
            uint32_t c = uint8_t(value[i++]);
            if (!c) break;
            if (c >= 0x80) {
                const unsigned trailing = c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 :
                    c >= 0xF0 && c <= 0xF4 ? 3 : 0;
                const uint32_t minimum = trailing == 1 ? 0x80 : trailing == 2 ? 0x800 : 0x10000;
                if (!trailing || i + trailing > value.size()) c = 0xFFFD;
                else {
                    uint32_t decoded = c & ((1u << (6 - trailing)) - 1);
                    bool valid = true;
                    for (unsigned j = 0; j < trailing; ++j) {
                        const uint8_t next = uint8_t(value[i + j]);
                        if ((next & 0xC0) != 0x80) { valid = false; break; }
                        decoded = (decoded << 6) | (next & 0x3F);
                    }
                    if (valid) i += trailing;
                    c = valid && decoded >= minimum && decoded <= 0x10FFFF &&
                        !(decoded >= 0xD800 && decoded <= 0xDFFF) ? decoded : 0xFFFD;
                }
            }
            if (c > 0xFFFF) {
                if (count + 2 > 430) break;
                c -= 0x10000; kernel::W16(start + 2 * count++, uint16_t(0xD800 | (c >> 10)));
                c = 0xDC00 | (c & 0x3FF);
            }
            kernel::W16(start + 2 * count++, uint16_t(c));
        }
        kernel::W16(start + 2 * count, 0);
        return start;
    }
    uint32_t Child(uint32_t root, std::string_view id) {
        const uint32_t name = Text(id); W32(scratch, 0);
        return int32_t(Invoke(0x826E1D00, {root, name, scratch})) < 0 ? 0 : R32(scratch);
    }
    bool BelongsTo(uint32_t handle, uint32_t root) {
        for (unsigned depth = 0; handle && depth < 32; ++depth) {
            if (handle == root) return true;
            W32(scratch, 0);
            if (int32_t(Invoke(0x826E18B8, {handle, scratch})) < 0) return false;
            handle = R32(scratch);
        }
        return false;
    }
};

bool SyncNavigation(Calls& call, const Scene& scene, const crackdown::PcOptionsSnapshot& state) {
    // XM2022 calls 826DFA70 with checkEnabled=0. Repair only authored PC
    // references, including original controls that enter the added column.
    if (!nav_scanned) {
        std::vector<uint32_t> pending{scene.handle}, visited;
        std::vector<NavLink> found;
        while (!pending.empty()) {
            const uint32_t handle = pending.back(); pending.pop_back();
            if (visited.size() == 1024 || std::find(visited.begin(), visited.end(), handle) != visited.end()) return false;
            visited.push_back(handle);
            const uint32_t control = call.Invoke(0x826DDE80, {handle, R32(crackdown::ImageValue(0x835AAB54, 0x835D2304))});
            int source = -1;
            if (Readable(control, 0x24)) {
                const auto id = call.Id(handle);
                for (unsigned i = 0; i < kIds.size(); ++i) if (id == kIds[i]) source = int(i);
            }
            if (Readable(control, 0x24)) for (uint32_t offset = 0x14; offset <= 0x20; offset += 4) {
                const auto id = Calls::String(R32(control + offset));
                for (unsigned i = 0; i < kIds.size(); ++i) if (id == kIds[i]) found.push_back({handle, offset, i, source});
            }
            for (uint32_t function : {0x826E1928u, 0x826E1998u}) {
                if (function == 0x826E1998 && handle == scene.handle) continue;
                W32(call.scratch, 0);
                if (int32_t(call.Invoke(function, {handle, call.scratch})) < 0) return false;
                if (const uint32_t next = R32(call.scratch)) pending.push_back(next);
            }
        }
        nav_links = std::move(found); nav_scanned = true;
    }
    for (const auto& link : nav_links) {
        const Scene current = TopScene();
        if (current.object != scene.object || current.handle != scene.handle) return false;
        const uint32_t control = call.Invoke(0x826DDE80, {link.handle, R32(crackdown::ImageValue(0x835AAB54, 0x835D2304))});
        if (!Readable(control, 0x24)) return false;
        unsigned target = link.target;
        const int step = link.offset == 0x14 || link.offset == 0x1C ? -1 : 1;
        bool found = false;
        for (unsigned pass = 0; pass < 2 && !found; ++pass) {
            target = link.target;
            for (unsigned tries = 0; tries < kIds.size(); ++tries) {
                if (state.controls[target + 1].enabled && (pass || int(target) != link.source)) { found = true; break; }
                target = (target + kIds.size() + step) % kIds.size();
            }
        }
        const auto desired = kIds[target];
        if (Calls::String(R32(control + link.offset)) == desired) continue;
        // Exactly the native type-5 property setter: synchronous owned copy,
        // with no custom Nav getter/setter or additional invalidation.
        call.Invoke(0x826D9D08, {control + link.offset, call.Text(desired)});
        if (Calls::String(R32(control + link.offset)) != desired) return false;
    }
    const Scene finished = TopScene();
    return finished.object == scene.object && finished.handle == scene.handle && finished.id == scene.id;
}

// Push a fresh native controllerOptions scene. Only the instance reached
// from Cheats uses these two buttons. The game owns transitions and Back.
void SyncCheats(Calls& call, const Scene& scene) {
    auto place = [&](uint32_t handle, float x, float y) {
        W32(call.scratch, std::bit_cast<uint32_t>(x));
        W32(call.scratch + 4, std::bit_cast<uint32_t>(y));
        W32(call.scratch + 8, 0);
        return int32_t(call.Invoke(0x826E1B20, {handle, call.scratch})) >= 0;
    };
    auto resize = [&](uint32_t handle, float width, float height) {
        // Native size setter takes a handle wrapper and floats in f1/f2.
        W32(call.scratch, handle);
        call.ctx.f[1] = width;
        call.ctx.f[2] = height;
        return int32_t(call.Invoke(0x826EEFD0, {call.scratch})) >= 0;
    };
    // The transition writes Background height and position after construction.
    // Keep its own opacity and scale animation. The setter skips identical sizes.
    if (cheat_display < 0) cheat_background = call.Child(scene.handle, "Background");
    if (!cheat_background || !resize(cheat_background, 480.f, 218.f) || !place(cheat_background, 400.f, 216.f)) return;
    const bool offline = crackdown::OfflineProfile();
    const int display = crackdown::cheat_choices.load() | (offline ? 0 : 256);
    if (cheat_display == display) return;
    auto text = [&](uint32_t handle, const char* value) {
        return handle && int32_t(call.Invoke(0x8269BA98, {handle, call.Text(value)})) >= 0;
    };
    if (cheat_display < 0) {
        const auto list = call.Child(scene.handle, "pcControlsList");
        const auto title = call.Child(scene.handle, "pageTitle");
        const auto status = call.Child(scene.handle, "pcStatus");
        const auto god = call.Child(scene.handle, "pcApply"), ammo = call.Child(scene.handle, "pcReset");
        if (!list || !title || !status || !god || !ammo || TopScene().object != scene.object) return;
        auto redirect = [&](uint32_t button, const char* other) {
            const auto control = call.Invoke(0x826DDE80, {button, R32(crackdown::ImageValue(0x835AAB54, 0x835D2304))});
            if (!Readable(control, 0x24)) return false;
            for (unsigned offset = 0x14; offset <= 0x20; offset += 4) {
                if (Calls::String(R32(control + offset)) != "pcControlsList") continue;
                call.Invoke(0x826D9D08, {control + offset, call.Text(other)});
                if (Calls::String(R32(control + offset)) != other) return false;
            }
            return true;
        };
        // The navbutton face runs from local X 13 to 371, inside a 440-wide control.
        if (!text(title, "Cheats") || !redirect(god, "pcReset") || !redirect(ammo, "pcApply") ||
            !resize(title, 110.f, 100.f) || !place(title, 406.f, 222.f) ||
            !resize(status, 404.f, 56.f) || !place(status, 440.f, 374.f) ||
            !place(god, 448.f, 260.f) || !place(ammo, 448.f, 309.f) ||
            int32_t(call.Invoke(0x826FA9E0, {list, 0})) < 0 || int32_t(call.Invoke(0x8269B820, {list, 0})) < 0) return;
        if (const auto footer = call.Child(scene.handle, "footer")) redirect(footer, "pcApply");
        cheat_buttons[0] = god;
        cheat_buttons[1] = ammo;
        call.Invoke(0x826DF800, {god, 0});
    }
    if (TopScene().object != scene.object ||
        !text(cheat_buttons[0], display & crackdown::kGodMode ? "God Mode     ON" : "God Mode     OFF") ||
        !text(cheat_buttons[1], display & crackdown::kInfiniteAmmo ? "Infinite Ammo     ON" : "Infinite Ammo     OFF") ||
        !text(call.Child(scene.handle, "pcStatus"), offline ?
              "Offline solo only. Resets on exit." :
              "Cheats unavailable in online play.")) return;
    cheat_display = display;
    LOGR("Native Cheats ready: scene=%02X choices=%02X offline=%d", scene.id, display & 255, offline);
}

bool HandlePress(PPCContext& ctx) {
    if (!crackdown::NativeMenuAssetsReady()) return false;
    const uint32_t message = uint32_t(ctx.r[4]), receiver = uint32_t(ctx.r[3]);
    if (syncing || !receiver || !Readable(message, 20) || !Calls::Valid(ctx)) return false;
    uint32_t handle = receiver;
    const bool notification = R32(message + 4) == 14;
    const bool navigation = R32(message + 4) == 2022;
    const uint32_t payload = R32(message + 16);
    if (notification) {
        // A realized ListItem reports Press to List, which reports its own
        // handle to the parent (826F2CFC -> 826EC3A8 -> 826FAE18).
        if (!Readable(payload, 16) || R32(payload) != 1) return false;
        handle = R32(payload + 4);
    } else if (navigation) {
        // XM_NAVIGATE (826FAB40) carries direction, source, target and a flag
        // that keeps focus in place. Let native navigation own every other key.
        if (!ready_object || !fov_slider || R32(message + 8) || !Readable(payload, 16) ||
            (R32(payload) != 2 && R32(payload) != 3)) return false;
        handle = R32(payload + 4);
        if (handle != fov_slider && handle != fov_label) return false;
    } else if (R32(message + 4) != 2021) return false;
    const Scene scene = TopScene();
    const int category = Category(scene.id);
    if (scene.handle && !navigation && IsCheatButton(scene.object, handle)) {
        if (!cheat_parent && !crackdown::PcSettingsInputCaptured()) {
            Calls call(ctx);
            cheat_parent = scene.object;
            const auto result = call.Invoke(0x82678C40, {});
            if (result != 1) {
                LOGE("Native Cheats: page request failed (%08X)", result);
                cheat_parent = 0;
            }
        }
        W32(message + 8, 1); ctx.r[3] = 0; return true;
    }
    if (!scene.handle || category < 0) return false;
    Calls call(ctx);
    if (!call.BelongsTo(receiver, scene.handle) || !call.BelongsTo(handle, scene.handle)) return false;
    const std::string id = call.Id(handle);
    const Scene current = TopScene();
    if (current.object != scene.object || current.handle != scene.handle || current.id != scene.id) return false;
    if (scene.object == cheat_page && (id == "pcApply" || id == "pcReset")) {
        if (!notification && cheat_display >= 0 && handle == cheat_buttons[id == "pcReset"] &&
            !crackdown::PcSettingsInputCaptured() && crackdown::OfflineProfile())
            crackdown::cheat_choices.fetch_xor(id == "pcApply" ? crackdown::kGodMode : crackdown::kInfiniteAmmo);
        W32(message + 8, 1); ctx.r[3] = 0; return true;
    }
    if (navigation) {
        const auto state = crackdown::ReadPcOptions();
        if (category != 0 || ready_object != scene.object || state.session != requested_session ||
            !state.active || !state.fov_percent || !state.controls[3].enabled ||
            crackdown::PcSettingsInputCaptured() || !call.Invoke(0x826E0418, {handle})) return false;
        crackdown::QueuePcFov(R32(payload) == 2 ? -1 : 1, true);
        W32(payload + 8, handle); W32(payload + 12, 1);
        W32(message + 8, 1); ctx.r[3] = 0; return true;
    }
    if (category == 2 && id == "pcControlsList") {
        const auto state = crackdown::ReadPcOptions();
        const int selected = int32_t(call.Invoke(0x826FA8C8, {handle, 0}));
        const Scene after = TopScene();
        if (after.object == scene.object && after.handle == scene.handle && after.id == scene.id &&
            ready_object == scene.object && state.active && state.session == requested_session &&
            state.category == 2 && !crackdown::PcSettingsInputCaptured() &&
            selected >= 0 && selected < int(state.input_rows.size()) && state.input_rows[size_t(selected)].enabled)
            crackdown::QueuePcControlRow(selected);
        W32(message + 8, 1); ctx.r[3] = 0; return true;
    }
    if (notification) return false;
    if (category != 2 && id == "reset_button") {
        const auto state = crackdown::ReadPcOptions();
        if (ready_object == scene.object && state.active && state.session == requested_session &&
            state.category == category && !crackdown::PcSettingsInputCaptured())
            crackdown::QueuePcOption(crackdown::PcOptionCommand::Defaults);
        return false; // Preserve the original Reset callback and its native option defaults.
    }
    for (size_t i = 0; i < kIds.size(); ++i) if (id == kIds[i]) {
        const auto state = crackdown::ReadPcOptions();
        if (ready_object == scene.object && state.active && state.session == requested_session &&
            state.category == category && state.controls[i + 1].enabled && !crackdown::PcSettingsInputCaptured())
            crackdown::QueuePcOption(static_cast<crackdown::PcOptionCommand>(i + 1));
        W32(message + 8, 1); ctx.r[3] = 0; return true;
    }
    return false;
}

bool SyncControlsList(Calls& call, const Scene& scene, const crackdown::PcOptionsSnapshot& state,
                      bool captured, bool last_captured) {
    const uint32_t list = call.Child(scene.handle, "pcControlsList");
    const uint32_t apply = call.Child(scene.handle, "pcApply"), reset = call.Child(scene.handle, "pcReset");
    if (!list || !apply || !reset || call.Invoke(0x826FA4D0, {list}) != state.input_rows.size()) return false;
    const uint32_t instance = call.Invoke(0x826DDE80, {list, R32(crackdown::ImageValue(0x835AAB90, 0x835D2340))});
    if (!Readable(instance, 0x90)) return false;
    W32(call.scratch, 0);
    const int selected = int32_t(call.Invoke(0x826FA8C8, {list, call.scratch}));
    const uint32_t item = R32(call.scratch);
    const bool focused = call.Invoke(0x826E0418, {list}) || (item && call.Invoke(0x826E0418, {item}));
    if (captured && !last_captured && restore_controls == ControlsFocus::None) {
        // The Guide can take focus from the two buttons as well as the list.
        if (focused) restore_controls = ControlsFocus::List;
        else if (call.Invoke(0x826E0418, {apply})) restore_controls = ControlsFocus::Apply;
        else if (call.Invoke(0x826E0418, {reset})) restore_controls = ControlsFocus::Defaults;
        restore_list_selection = selected;
        restore_list_top = int32_t(R32(instance + 0x80));
    }
    for (size_t i = 0; i < state.input_rows.size(); ++i) {
        const Scene current = TopScene();
        if (current.object != scene.object || current.handle != scene.handle || current.id != scene.id) return false;
        // Indexed native text setter owns its copy; unlike ItemsText rebuilding,
        // this leaves the native list's logical selection and viewport intact.
        if (int32_t(call.Invoke(0x826F9E48, {list, uint32_t(i), call.Text(state.input_rows[i].text)})) < 0) return false;
    }
    if (int32_t(call.Invoke(0x826FA9E0, {list, !captured})) < 0) return false;
    for (const auto [handle, index] : {std::pair{apply, 7u}, std::pair{reset, 8u}}) {
        if (int32_t(call.Invoke(0x8269BA98, {handle, call.Text(state.controls[index].text)})) < 0 ||
            int32_t(call.Invoke(0x826FA9E0, {handle, state.controls[index].enabled && !captured})) < 0) return false;
    }
    if (!captured && restore_controls == ControlsFocus::List) {
        if (restore_list_top >= 0 && restore_list_top < int(state.input_rows.size()) &&
            int32_t(R32(instance + 0x80)) != restore_list_top &&
            int32_t(call.Invoke(0x826FA440, {list, uint32_t(restore_list_top)})) < 0) return false;
        if (restore_list_selection >= 0 && restore_list_selection < int(state.input_rows.size()) &&
            selected != restore_list_selection &&
            int32_t(call.Invoke(0x8269B5D8, {list, uint32_t(restore_list_selection)})) < 0) return false;
        if (!focused && int32_t(call.Invoke(0x826DF800, {list, 0})) < 0) return false;
        restore_controls = ControlsFocus::None;
    } else if (!captured && restore_controls != ControlsFocus::None) {
        const uint32_t button = restore_controls == ControlsFocus::Apply ? apply : reset;
        if (!call.Invoke(0x826E0418, {button}) && int32_t(call.Invoke(0x826DF800, {button, 0})) < 0) return false;
        restore_controls = ControlsFocus::None;
    }
    return true;
}
} // namespace native_options

PPC_EXTERN_FUNC(__imp__sub_8269C3C0);
PPC_FUNC(sub_8269C3C0) {
    if (!native_options::HandlePress(ctx)) __imp__sub_8269C3C0(ctx, base);
}

bool IsNativeFovSlider(uint32_t handle) {
    return native_options::ready_object && handle && handle == native_options::fov_slider;
}

void CloseNativePcOptions(PPCContext& ctx, uint8_t*) {
    if (!crackdown::NativeMenuAssetsReady()) return;
    const uint32_t object = uint32_t(ctx.r[3]);
    if (object >= 0x88 && object - 0x88 == native_options::cheat_parent) native_options::cheat_parent = 0;
    if (object >= 0x88 && object - 0x88 == native_options::cheat_page) native_options::cheat_page = 0;
    // Base destructor receives screen+88; the native constructor stores id+80.
    if (object >= 0x88 && object - 0x88 == native_options::watched_object &&
        native_options::Readable(object - 8, 4)) {
        const int category = native_options::Category(kernel::R32(object - 8));
        if (category >= 0) {
            native_options::ready_object = 0;
            crackdown::visible_fov_percent = 0;
            crackdown::ClosePcSettings(category);
        }
    }
}

void SyncNativePcOptions(PPCContext& ctx, uint8_t*) {
    using namespace native_options;
    static uint64_t last_revision = UINT64_MAX;
    static bool last_captured = false;
    static int restore_focus = -1;
    const Scene scene = crackdown::NativeMenuAssetsReady() ? TopScene() : Scene{};
    const int category = Category(scene.id);
    if (cheat_parent && scene.object && scene.object != cheat_parent) {
        if (category == 2) {
            cheat_page = scene.object;
            cheat_display = -1;
        }
        cheat_parent = 0;
    }
    if (cheat_page && scene.object == cheat_page && category == 2) {
        if (syncing || !Calls::Valid(ctx)) return;
        Calls call(ctx);
        SyncCheats(call, scene);
        return;
    }
    if (category < 0 || !scene.handle) {
        if (watched_object) crackdown::ClosePcSettings(watched_category);
        watched_object = watched_handle = ready_object = 0; watched_category = -1;
        crackdown::visible_fov_percent = 0;
        last_revision = UINT64_MAX; restore_focus = -1;
        requested_session = 0;
        nav_links.clear(); nav_scanned = false;
        restore_controls = ControlsFocus::None;
        return;
    }
    if (syncing || !Calls::Valid(ctx)) return;
    const bool new_scene = scene.object != watched_object || scene.handle != watched_handle || category != watched_category;
    if (new_scene) {
        requested_session = crackdown::OpenPcSettings(category);
        crackdown::visible_fov_percent = 0;
        restore_focus = -1; ready_object = 0;
        watched_object = scene.object; watched_handle = scene.handle; watched_category = category;
        last_revision = UINT64_MAX;
        nav_links.clear(); nav_scanned = false;
        restore_controls = ControlsFocus::None;
        last_captured = false;
    }
    const auto state = crackdown::ReadPcOptions();
    if (!requested_session || state.session != requested_session || state.category != category) return;
    const bool captured = crackdown::PcSettingsInputCaptured();
    if (!state.active) return;
    if (!new_scene && ready_object == scene.object && state.revision == last_revision && captured == last_captured) {
        Calls call(ctx);
        ready_object = (category == 2 || SyncNavigation(call, scene, state)) ? scene.object : 0;
        return;
    }
    ready_object = 0;
    fov_label = fov_slider = 0;
    Calls call(ctx);
    struct Suppress { Suppress() { syncing = true; } ~Suppress() { syncing = false; } } suppress;
    if (category == 2) {
        if (!SyncControlsList(call, scene, state, captured, last_captured)) return;
    } else {
        std::array<uint32_t, kIds.size()> handles{};
        int focused = -1;
        for (size_t i = 0; i < kIds.size(); ++i) {
            handles[i] = call.Child(scene.handle, kIds[i]);
            if (!handles[i]) return; // Original loading/transition may not be finished.
            if (call.Invoke(0x826E0418, {handles[i]})) focused = int(i);
        }
        if (focused >= 0) restore_focus = focused;
        else if (!last_captured && !captured) restore_focus = -1;
        for (size_t i = 0; i < handles.size(); ++i) {
            const Scene current = TopScene();
            if (current.object != scene.object || current.handle != scene.handle) return;
            // Both APIs validate handles. SetText copies UTF-16 into native-owned
            // storage synchronously, so this bounded scratch string is not retained.
            if (int32_t(call.Invoke(0x8269BA98, {handles[i], call.Text(state.controls[i + 1].text)})) < 0 ||
                int32_t(call.Invoke(0x826FA9E0, {handles[i], state.controls[i + 1].enabled && !captured})) < 0) return;
        }
        if (!SyncNavigation(call, scene, state)) return;
        if (category == 0 && state.fov_percent && state.controls[3].enabled && !captured) {
            fov_label = handles[1];
            fov_slider = handles[2];
        }
        if (!captured && restore_focus >= 0) {
            int focus = restore_focus;
            if (focus < 0 || !state.controls[size_t(focus) + 1].enabled) {
                focus = -1;
                for (size_t i = 0; i < handles.size(); ++i) if (state.controls[i + 1].enabled) { focus = int(i); break; }
            }
            // Native SetFocus sends loss/gain notifications even for the same handle.
            if (focus >= 0 && !call.Invoke(0x826E0418, {handles[size_t(focus)]}))
                call.Invoke(0x826DF800, {handles[size_t(focus)], 0});
        }
    }
    const uint32_t status = call.Child(scene.handle, "pcStatus");
    if (!status || int32_t(call.Invoke(0x8269BA98, {status, call.Text(state.status)})) < 0) return;
    const uint32_t heading = call.Child(scene.handle, "pcCategory");
    if (heading && (int32_t(call.Invoke(0x8269BA98, {heading, call.Text(state.controls[0].text)})) < 0 ||
        int32_t(call.Invoke(0x826FA9E0, {heading, 0})) < 0)) return;
    const Scene finished = TopScene();
    if (finished.object != scene.object || finished.handle != scene.handle || finished.id != scene.id) return;
    if (last_revision == UINT64_MAX) {
        static unsigned ready_logs = 0;
        if (ready_logs++ < 16) LOGR("Native PC options ready: category=%d scene=%02X session=%llu", category, scene.id,
            static_cast<unsigned long long>(requested_session));
    }
    ready_object = scene.object;
    crackdown::visible_fov_percent = state.fov_percent;
    last_revision = state.revision; last_captured = captured;
}
