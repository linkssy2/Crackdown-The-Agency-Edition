#include "menu_functions.h"
#include "cpu/ppc_context.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "core/log.h"
#include "../common/menu_mouse.h"
#include "../common/settings_menu.h"
#include "native_options.h"

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <string_view>

namespace {
using kernel::R32;
using kernel::W32;
bool Readable(uint32_t address, uint32_t size) {
    if (!address || address > UINT32_MAX - size) return false;
    for (uint64_t at = address; at < uint64_t(address) + size; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}
float Float(uint32_t address) { return std::bit_cast<float>(R32(address)); }

struct NativeUi {
    PPCContext call;
    uint32_t scratch;
    std::array<uint32_t, 7> action_classes{};
    explicit NativeUi(const PPCContext& parent) : call(parent), scratch(uint32_t(parent.r[1]) - 512) {
        call.r[1] = scratch;
        W32(scratch, uint32_t(parent.r[1]));
        scratch += 0x60;
        // Registered original classes: Button, Checkbox, RadioButton, Slider, List, Edit, ScrollEnd.
        const uint32_t names[] = {crackdown::ImageValue(0x820DBE94, 0x820E4E98), crackdown::ImageValue(0x820DBEE8, 0x820E4F88), crackdown::ImageValue(0x820EB4B0, 0x820F5C00),
                                      crackdown::ImageValue(0x820DC020, 0x820E5370), crackdown::ImageValue(0x820DBE0C, 0x820E4D2C), crackdown::ImageValue(0x820DBF2C, 0x820E505C), crackdown::ImageValue(0x820E29FC, 0x820EC534)};
        for (unsigned i = 0; i < action_classes.size(); ++i)
            action_classes[i] = Invoke(0x826D86C8, {names[i]});
    }
    uint32_t Invoke(uint32_t function, std::initializer_list<uint32_t> args) {
        const auto target = crackdown::MenuFunction(function);
        return target ? uint32_t(kernel::CallGuest(call, target, args)) : 0x80070057u;
    }
    uint32_t Element(uint32_t handle) {
        return Invoke(0x826DDE80, {handle, R32(crackdown::ImageValue(0x835AAB48, 0x835D22F8))});
    }
    uint32_t Control(uint32_t handle) {
        return Invoke(0x826DDE80, {handle, R32(crackdown::ImageValue(0x835AAB54, 0x835D2304))});
    }
    bool Actionable(uint32_t handle) {
        for (uint32_t type : action_classes)
            if (type && Invoke(0x826DDE80, {handle, type})) return true;
        return false;
    }
    uint32_t Link(uint32_t handle, uint32_t function) {
        W32(scratch, 0);
        return int32_t(Invoke(function, {handle, scratch})) < 0 ? 0 : R32(scratch);
    }
    bool Bounds(uint32_t handle, float& width, float& height) {
        W32(scratch, 0); W32(scratch + 4, 0);
        if (int32_t(Invoke(0x826E3E88, {handle, scratch, scratch + 4})) < 0) return false;
        width = Float(scratch); height = Float(scratch + 4);
        return std::isfinite(width) && std::isfinite(height) && width > 0 && height > 0;
    }
    bool LocalPoint(uint32_t handle, float x, float y, float& local_x, float& local_y,
                    float& width, float& height) {
        if (!Bounds(handle, width, height)) return false;
        if (int32_t(Invoke(0x826E1A78, {handle, scratch})) < 0) return false;
        // Original composed transform includes animated parents, scale and rotation.
        const float p = Float(scratch + 12), q = Float(scratch + 28), w = Float(scratch + 60);
        const float a = Float(scratch) - x * p, b = Float(scratch + 4) - y * p;
        const float c = Float(scratch + 16) - x * q, d = Float(scratch + 20) - y * q;
        const float tx = Float(scratch + 48), ty = Float(scratch + 52);
        const float determinant = a * d - b * c;
        if (!std::isfinite(determinant) || std::abs(determinant) < 1e-8f) return false;
        x = x * w - tx; y = y * w - ty;
        local_x = (x * d - y * c) / determinant;
        local_y = (y * a - x * b) / determinant;
        return std::isfinite(local_x) && std::isfinite(local_y);
    }
    bool VolumeTrack(uint32_t visual, float width, float height) {
        constexpr std::array<std::u16string_view, 1> track = {u"VolumeSlider"};
        return width == 215 && (height == 73 || height == 59) && visual && IdIndex(visual, track) == 0;
    }
    // The first child of a skinned XuiControl is its named XuiVisual.
    // Use the painted face in control-local units, including animated parents.
    bool Contains(uint32_t handle, float x, float y, float* center_distance = nullptr, uint32_t visual = 0) {
        float lx, ly, width, height;
        if (!LocalPoint(handle, x, y, lx, ly, width, height)) return false;
        if (center_distance) *center_distance = std::abs(lx - width * .5f);
        if (lx < 0 || ly < 0 || lx >= width || ly >= height + 26) return false;
        if (!visual) return ly < height;
        if (VolumeTrack(visual, width, height))
            return lx >= 19 && lx < 215 && ly >= 48 && ly < 69;
        constexpr std::array<std::u16string_view, 6> styles = {
            u"mainmenu_left", u"mainmenu_center", u"mainmenu_right",
            u"new-subMenuButton", u"new-subMenuButton1", u"new-subMenuButton2"};
        const int style = IdIndex(visual, styles);
        if (style >= 0 && style <= 2) {
            // Only the placeholders select pages. The selected page paints a
            // second copy which otherwise steals focus in the transparent gaps.
            if (TabHeaderIndex(handle, true) >= 0) return false;
            if (TabHeaderIndex(handle) == style) {
                const float dy = ly - 15.5f;
                if (dy < 0 || dy >= 32.5f) return false;
                if (style == 1) return lx >= 29 && lx < width - 65;
                const float slope = dy * (25.f / 32.5f);
                return lx >= 12 + (style == 0 ? slope : 0) &&
                       lx < width - 29 - (style == 2 ? slope : 0);
            }
        } else if (style >= 3 && style <= 5) {
            // The 200-wide NineGrid is anchored inside a 256-wide visual.
            // Exclude the 13-texel margins, glow and clipped upper-left corner.
            const bool label = style == 3;
            const float v = ly * (label ? 51 : 53) / (height + (label ? 23 : 26));
            return v >= 13 && v < (label ? 38 : 40) && lx < width - 69 &&
                   lx >= 13 + std::max(0.f, 23 - v);
        }
        return ly < height;
    }
    bool Slider(uint32_t handle, float x, float y, int wheel = 0) {
        if (IsNativeFovSlider(handle)) {
            if (wheel) crackdown::QueuePcFov(wheel > 0 ? 1 : -1, true);
            else {
                float lx, ly, width, height;
                if (!LocalPoint(handle, x, y, lx, ly, width, height)) return true;
                const float fraction = (lx - crackdown::kFovTrackStart) / crackdown::kFovTrackWidth;
                crackdown::QueuePcFov(int(std::lround(std::clamp(fraction, 0.f, 1.f) * crackdown::kFovSteps)));
            }
            return true;
        }
        const uint32_t slider = Invoke(0x826DDE80, {handle, action_classes[3]});
        if (!Readable(slider, 0x4C)) return false;
        int64_t minimum = int32_t(R32(slider + 0x10)), maximum = int32_t(R32(slider + 0x14));
        if (maximum < minimum) return false;
        int64_t value;
        if (wheel) value = int32_t(R32(slider + 0x18)) +
                           int64_t(int32_t(R32(slider + 0x1C))) * (wheel > 0 ? 1 : -1);
        else {
            float lx, ly, width, height;
            if (!LocalPoint(handle, x, y, lx, ly, width, height)) return false;
            if (VolumeTrack(Link(handle, 0x826E1928), width, height)) { lx -= 19; width = 195; }
            const float fraction = std::clamp((R32(slider + 0x48) & 1) ? ly / height : lx / width, 0.0f, 1.0f);
            value = minimum + int64_t(std::llround(double(maximum - minimum) * fraction));
        }
        Invoke(0x826F4C30, {slider, uint32_t(std::clamp(value, minimum, maximum))});
        return true;
    }
    struct ListTarget {
        uint32_t list = 0, instance = 0, item = 0;
        int index = -1, scroll = 0;
    };
    ListTarget List(uint32_t handle, float x, float y, uint32_t skins = 0) {
        uint32_t child = 0;
        for (unsigned depth = 0; handle && depth < 32; ++depth) {
            const uint32_t list = Invoke(0x826DDE80, {handle, action_classes[4]});
            if (Readable(list, 0x90)) {
                ListTarget target{handle, list};
                if (child && child == R32(list + 0x1C)) target.scroll = -1;
                else if (child && child == R32(list + 0x18)) target.scroll = 1;
                if (target.scroll || !child) return target;
                if (handle == skins) {
                    // The 272x304 portrait extends below its 229-high list.
                    // Both frame textures have 32 units of transparent padding
                    // and an 18-unit bevel in the upper left.
                    float lx, ly, width, height;
                    if (!LocalPoint(child, x, y, lx, ly, width, height) ||
                        lx < 32 || lx >= 240 || ly < 32 || ly >= 272 || lx + ly < 82) return target;
                } else if (!Contains(handle, x, y)) return target;
                const uint32_t count = R32(list + 0x6C), rows = R32(list + 0x70);
                if (count > 1024 || !Readable(rows, count * 4)) return target;
                for (unsigned i = 0; i < count; ++i) if (R32(rows + i * 4) == child) {
                    const uint32_t control = Control(child);
                    if (!Readable(control, 0x14) || !(R32(control + 0x10) & 1)) return target;
                    const uint32_t index = R32(control + 0xC);
                    if (index < R32(list + 0x88) && index <= INT32_MAX) {
                        target.item = child; target.index = int(index);
                    }
                    return target;
                }
                return target;
            }
            child = handle; handle = Link(handle, 0x826E18B8);
        }
        return {};
    }
    void Scroll(const ListTarget& target, int delta) {
        const int64_t top = int32_t(R32(target.instance + 0x80));
        // Native SetTop clamps to the layout's last page and rebinds realized rows.
        Invoke(0x826FA440, {target.list, uint32_t(std::clamp(top + delta, int64_t(0), int64_t(INT32_MAX)))});
    }
    int TabHeaderIndex(uint32_t handle, bool overlay = false) {
        constexpr std::array<std::u16string_view, 3> placeholders = {
            u"gamePlaceholder", u"mainMenuPlaceholder", u"agencyPlaceholder"};
        constexpr std::array<std::u16string_view, 3> selected = {
            u"optionsButton", u"mainMenuButton", u"agencyInfo"};
        return IdIndex(handle, overlay ? selected : placeholders);
    }
    template<size_t N>
    int IdIndex(uint32_t handle, const std::array<std::u16string_view, N>& ids) {
        W32(scratch, 0);
        if (int32_t(Invoke(0x826E1CA8, {handle, scratch})) < 0) return -1;
        const uint32_t name = R32(scratch);
        for (unsigned i = 0; i < ids.size(); ++i) {
            if (!Readable(name, uint32_t((ids[i].size() + 1) * 2))) continue;
            size_t c = 0;
            while (c < ids[i].size() && kernel::R16(name + uint32_t(c * 2)) == ids[i][c]) ++c;
            if (c == ids[i].size() && !kernel::R16(name + uint32_t(c * 2))) return int(i);
        }
        return -1;
    }
    bool SelectOnClick(uint32_t handle) {
        // Contrast and Small Speaker Mode commit on focus. Other radio groups
        // (including subtitles) use the same child IDs, so match their parent.
        constexpr std::array<std::u16string_view, 2> groups = {u"preset", u"speakerChoices"};
        if (!action_classes[2] || !Invoke(0x826DDE80, {handle, action_classes[2]})) return false;
        const uint32_t parent = Link(handle, 0x826E18B8);
        return parent && IdIndex(parent, groups) >= 0;
    }
    uint32_t ActiveTabPage(uint32_t parent) {
        const uint32_t tab = Invoke(0x826DDE80, {parent, R32(crackdown::ImageValue(0x835AABAC, 0x835D235C))});
        if (!Readable(tab, 0x14) || (R32(tab + 4) & 4) ||
            R32(tab + 8) != 3 || R32(tab + 0xC) >= 3) return 0;
        const uint32_t selected = R32(tab + 0x10);
        if (!selected || Link(selected, 0x826E18B8) != parent) return 0;
        const uint32_t element = Element(selected), control = Control(selected);
        if (!Readable(element, 0xF0) || (R32(element + 0xEC) & 5) != 1 ||
            (control && (!Readable(control, 0x14) || !(R32(control + 0x10) & 1)))) return 0;
        return selected;
    }
    bool TabHeadersVisible(const std::array<uint32_t, 3>& parents) {
        // Only the authored main/pause menu header family can recover absent
        // native focus. Ordinary scenes and gameplay HUDs still require focus.
        return parents[0] && parents[1] == parents[0] && parents[2] == parents[0] && ActiveTabPage(parents[0]);
    }
    enum class TabResult { Unchanged, Transitioning, Changed };
    TabResult SelectTab(uint32_t parent, unsigned selected) {
        // These original placeholders overlay Tab1/2/3 headers but have no
        // Press callback. Use the same animated selection API as 82624380.
        const uint32_t tab = Invoke(0x826DDE80, {parent, R32(crackdown::ImageValue(0x835AABAC, 0x835D235C))});
        if (!Readable(tab, 0x10)) return TabResult::Unchanged;
        const uint32_t flags = R32(tab + 4);
        // Preserve native key-navigation disable and transition-interrupt rules.
        if ((flags & 4) || R32(tab + 8) != 3 || selected >= 3 ||
            R32(tab + 0xC) >= 3 || selected == R32(tab + 0xC))
            return TabResult::Unchanged;
        if ((flags & 8) && !(flags & 2)) return TabResult::Transitioning;
        return int32_t(Invoke(0x826F89F0, {tab, selected, 1})) < 0 ?
               TabResult::Unchanged : TabResult::Changed;
    }
    void Key(uint32_t manager, uint16_t key) {
        // The title's existing input dispatch preserves Back, tabs and native sounds.
        for (uint16_t state : {uint16_t(1), uint16_t(2)}) {
            W32(scratch, uint32_t(key) << 16);
            W32(scratch + 4, uint32_t(state) << 16); // user zero, no HID code
            Invoke(0x8261C1E0, {manager, scratch});
        }
    }
    void Press(uint32_t handle) {
        const uint32_t message = scratch, payload = scratch + 32;
        Invoke(0x826FA690, {message, payload, 0}); // original XM_PRESS initializer
        Invoke(0x826D9790, {handle, message});
    }
};

uint32_t TopScene(uint32_t* object = nullptr) {
    const uint32_t manager = R32(crackdown::SceneManagerSlot());
    if (!Readable(manager, 0x30)) return 0;
    const uint32_t begin = R32(manager + 0x28), end = R32(manager + 0x2C);
    if (!begin || end < begin || end - begin < 12 || (end - begin) % 12 ||
        end - begin > 12 * 128 || !Readable(end - 4, 4)) return 0;
    const uint32_t scene = R32(end - 4);
    if (!Readable(scene, 0x88)) return 0;
    if (object) *object = scene;
    const uint32_t wrapper = R32(scene + 0x84);
    return Readable(wrapper, 8) ? R32(wrapper + 4) : 0;
}

constexpr std::array<std::u16string_view, 1> district_scene = {u"NewDistrictMap"};
uint32_t DistrictPage(NativeUi& ui, uint32_t object) {
    if (!Readable(object, 0x90)) return 0;
    const uint32_t map = R32(object + 0x8C);
    if (!Readable(map, 976) || R32(map) != crackdown::ImageValue(0x820E5F20, 0x820F05A4) ||
        R32(map + 8) != R32(object + 0x84)) return 0;
    const uint32_t tab = R32(map + 168);
    if (tab != 1 && tab != 2) return 0;
    const uint32_t wrapper = R32(map + (tab == 1 ? 120 : 116));
    if (!Readable(wrapper, 8)) return 0;
    const uint32_t page = R32(wrapper + 4), element = page ? ui.Element(page) : 0;
    return Readable(element, 0xF0) && (R32(element + 0xEC) & 5) == 1 ? page : 0;
}

// The district map owns compact lists of unlocked locations and available bosses.
// Its focus callbacks (TU6 826AF758 / 826AF928) ignore the hovered handle and
// step the previous selection in the last controller direction.
void DistrictPointer(NativeUi& ui, uint32_t manager, uint32_t scene, uint32_t object,
                     uint32_t hit, float x, float y, const crackdown::MenuMouseEvent& event,
                     uint32_t& pressed, int& pressed_index) {
    using Action = crackdown::MenuMouseAction;
    const uint32_t down = pressed;
    if (event.action != Action::Move) pressed = 0;
    const uint32_t page = DistrictPage(ui, object);
    if (!page) return;
    const uint32_t map = R32(object + 0x8C), tab = R32(map + 168);
    const bool supply = tab == 1;
    // Both arrows are painted on one 269x35 image inside the active page.
    float lx, ly, width, height;
    if (ui.LocalPoint(page, x, y, lx, ly, width, height) && ly >= 0 && ly < 35) {
        const float edge = std::min(lx, 269 - lx);
        if (edge >= 0 && edge < 18 && edge + 1 >= std::abs(ly - 17)) {
            const int direction = lx < 18 ? -1 : 1;
            if (event.action == Action::Down) { pressed = page; pressed_index = direction; }
            if (event.action == Action::Up && down == page && pressed_index == direction)
                ui.Key(manager, direction < 0 ? 0x5812 : 0x5813);
            return;
        }
    }
    if (!hit || ui.Link(hit, 0x826E18B8) != page) return;
    const uint32_t start = map + (supply ? 192 : 688), end = R32(start - 16);
    const uint32_t stride = supply ? 80 : 16, selected = map + (supply ? 164 : 160);
    if (end <= start || end > map + (supply ? 672 : 800) || (end - start) % stride) return;
    const uint32_t count = (end - start) / stride;
    auto row = [&](uint32_t index) {
        const uint32_t button = R32(start + stride * index);
        return Readable(button, 8) ? R32(button + 4) : 0u;
    };
    uint32_t index = 0;
    while (index < count && row(index) != hit) ++index;
    const uint32_t previous = R32(selected);
    if (index == count || previous >= count) return;
    if (event.action == Action::Wheel) {
        index = (previous + (event.wheel > 0 ? count - 1 : 1)) % count;
        hit = row(index);
        if (!hit || ui.Link(hit, 0x826E18B8) != page) return;
    }
    const uint32_t control = ui.Control(hit), element = ui.Element(hit);
    if (!Readable(control, 0x14) || !(R32(control + 0x10) & 1) ||
        !Readable(element, 0xF0) || (R32(element + 0xEC) & 5) != 1) return;
    if (previous != index || !ui.Invoke(0x826E0418, {hit})) {
        // Both callbacks prioritize Down. With no direction the boss tab resets
        // to zero. Seed the preceding enabled slot for one synchronous focus.
        const uint8_t was_down = kernel::R8(map + 964);
        W32(selected, index ? index - 1 : count - 1);
        kernel::W8(map + 964, 1);
        ui.Invoke(0x826DF800, {hit, 0});
        uint32_t current = 0;
        if (TopScene(&current) != scene || current != object || R32(object + 0x8C) != map ||
            !Readable(map, 976)) { pressed = 0; return; }
        kernel::W8(map + 964, was_down);
        if (R32(selected) != index) { W32(selected, previous); pressed = 0; return; }
        if (crackdown::PcSettingsInputCaptured() || R32(map + 168) != tab ||
            R32(start - 16) != end || row(index) != hit || !ui.Invoke(0x826E0418, {hit})) {
            pressed = 0; return;
        }
    }
    if (event.action == Action::Down) { pressed = hit; pressed_index = int(index); }
    if (event.action == Action::Up && down == hit && pressed_index == int(index)) ui.Press(hit);
}

// Campaign uses a horizontal TabScene with separate arrow labels, and a
// recentering list whose adjacent portraits are recycled after every step.
struct CampaignSelectors {
    uint32_t difficulty = 0, page = 0, skins = 0;
    std::array<uint32_t, 4> arrows{};

    void Find(NativeUi& ui, uint32_t scene) {
        constexpr std::array<std::u16string_view, 1> popup = {u"solo-co-opSettingsPopUp"};
        constexpr std::array<std::u16string_view, 6> ids = {
            u"XuiScene_Difficulty_LeftArrow", u"XuiScene_Difficulty_RightArrow",
            u"XuiScene-AgentArrow-Left", u"XuiScene-AgentArrow-Right",
            u"XuiTabScene1", u"scrollingSkins"};
        if (!scene || ui.IdIndex(scene, popup) < 0) return;
        unsigned count = 0;
        for (uint32_t child = ui.Link(scene, 0x826E1928); child && ++count <= 128;
             child = ui.Link(child, 0x826E1998)) {
            const int id = ui.IdIndex(child, ids);
            if (id < 0) continue;
            const uint32_t element = ui.Element(child), control = ui.Control(child);
            if (!Readable(element, 0xF0) || (R32(element + 0xEC) & 5) != 1 ||
                (control && (!Readable(control, 0x14) || !(R32(control + 0x10) & 1)))) continue;
            if (id < 4) arrows[id] = child;
            else if (id == 4) {
                page = ui.ActiveTabPage(child);
                if (page) difficulty = child;
            } else if (id == 5 && ui.Invoke(0x826DDE80, {child, ui.action_classes[4]})) skins = child;
        }
    }
    uint32_t Target(NativeUi& ui, const NativeUi::ListTarget& list, float x, float y, int& step) const {
        for (unsigned i = 0; i < arrows.size(); ++i) {
            const uint32_t target = i < 2 ? difficulty : skins;
            if (target && arrows[i] && ui.Contains(arrows[i], x, y)) {
                step = i % 2 ? 1 : -1;
                return target;
            }
        }
        if (page && ui.Contains(page, x, y, nullptr, ui.Link(page, 0x826E1928))) return difficulty;
        if (!skins || list.list != skins || !list.item) return 0;
        const int current = int32_t(ui.Invoke(0x826FA8C8, {skins, 0}));
        step = (list.index > current) - (list.index < current);
        return skins;
    }
};

struct Hit {
    uint32_t handle = 0;
    uint32_t focus = 0;
    unsigned controls = 0, visited = 0;
    bool focused = false;
    std::array<uint32_t, 3> tab_header_parents{};
    uint32_t tab_parent = 0;
    int tab_index = -1;
    float tab_distance = 0;

    bool FocusWithin(NativeUi& ui, uint32_t owner) const {
        // Native focus lands on the selected portrait or a decoration inside
        // the active difficulty page. Neither is the selector itself.
        uint32_t current = focus;
        for (unsigned depth = 0; owner && current && depth < 32; ++depth) {
            if (current == owner) return true;
            current = ui.Link(current, 0x826E18B8);
        }
        return false;
    }

    void Consider(NativeUi& ui, uint32_t candidate, float distance) {
        // The three headers overlap by 45 and 65 canvas units. The selected
        // scene then draws another copy of its header above the placeholders.
        const int index = ui.TabHeaderIndex(candidate);
        const uint32_t parent = index >= 0 ? ui.Link(candidate, 0x826E18B8) : 0;
        if (tab_parent) {
            if (parent == tab_parent && distance >= tab_distance) return;
            if (!parent && ui.TabHeaderIndex(candidate, true) >= 0) {
                const uint32_t page = ui.Link(candidate, 0x826E18B8);
                if (page && ui.Link(page, 0x826E18B8) == tab_parent) return;
            }
        }
        handle = candidate;
        tab_parent = parent;
        tab_index = index;
        tab_distance = distance;
    }
};
void Visit(NativeUi& ui, uint32_t handle, float x, float y, Hit& hit,
           bool hit_testing = true, unsigned depth = 0, bool ancestor_focused = false) {
    if (!handle || hit.visited++ >= 1024 || depth >= 32) return;
    const uint32_t element = ui.Element(handle);
    if (!Readable(element, 0xF0) || !(R32(element + 0xEC) & 1) || (R32(element + 0xEC) & 4)) return;
    // Resolve parent dirtiness first; the original transform update propagates
    // the resulting world matrix to animated descendants.
    if (hit_testing && int32_t(ui.Invoke(0x826E1A78, {handle, ui.scratch})) < 0) return;
    const uint32_t first = ui.Link(handle, 0x826E1928);
    const uint32_t control = ui.Control(handle);
    if (control) {
        if (!Readable(control, 0x14) || !(R32(control + 0x10) & 1)) return;
        if (ui.Invoke(0x826E0418, {handle})) {
            hit.focus = handle;
            ancestor_focused = true;
        }
        if (ui.Actionable(handle)) {
            ++hit.controls;
            hit.focused |= ancestor_focused;
            if (!hit_testing) {
                const int header = ui.TabHeaderIndex(handle);
                if (header >= 0) hit.tab_header_parents[header] = ui.Link(handle, 0x826E18B8);
            }
            float distance;
            if (hit_testing && ui.Contains(handle, x, y, &distance, first)) hit.Consider(ui, handle, distance);
        }
    }
    // Draw order is sibling order; deeper/later controls take precedence.
    for (uint32_t child = first; child && hit.visited < 1024;
         child = ui.Link(child, 0x826E1998)) Visit(ui, child, x, y, hit, hit_testing, depth + 1, ancestor_focused);
}
}

void UpdateNativeMenuMouse(PPCContext& ctx, uint8_t* base) {
    SyncNativePcOptions(ctx, base);
    // 8261C410: native animation/deferred processing has finished; UI lock is held.
    const uint32_t manager = uint32_t(ctx.r[30]);
    if (!Readable(manager, 0x98) || uint32_t(ctx.r[1]) < 512 ||
        !Readable(uint32_t(ctx.r[1]) - 512, 512)) {
        crackdown::PublishNativeMenuMouse(false);
        return;
    }
    NativeUi ui(ctx);
    uint32_t object = 0;
    const uint32_t root = R32(manager + 8), scene = TopScene(&object);
    float width = 0, height = 0;
    Hit state;
    if (root && ui.Bounds(root, width, height)) Visit(ui, scene ? scene : root, 0, 0, state, false);
    // An empty district tab has no focusable rows. Its arrows still work.
    // Keep requiring native focus on generic pages.
    const bool tab_headers = ui.TabHeadersVisible(state.tab_header_parents);
    CampaignSelectors campaign;
    if (state.controls) campaign.Find(ui, scene ? scene : root);
    const bool visible = state.controls != 0 && (state.focused || tab_headers ||
        state.FocusWithin(ui, campaign.difficulty) ||
        (scene && ui.IdIndex(scene, district_scene) == 0 && DistrictPage(ui, object)));
    crackdown::PublishNativeMenuMouse(visible);
    static uint32_t previous_scene = 0;
    static bool previous_visible = false;
    static bool previous_focus = false, previous_tab_headers = false;
    static unsigned transitions = 0;
    if (transitions < 64 && (previous_scene != scene || previous_visible != visible ||
                            previous_focus != state.focused || previous_tab_headers != tab_headers)) {
        LOGR("native-menu scene=%08X root=%08X controls=%u visible=%d focus=%d tab_headers=%d canvas=%.0fx%.0f",
             scene, root, state.controls, visible, state.focused, tab_headers, width, height);
        ++transitions; previous_scene = scene; previous_visible = visible;
        previous_focus = state.focused; previous_tab_headers = tab_headers;
    }
    auto events = crackdown::TakeNativeMenuMouse();
    static uint32_t pressed = 0, pressed_scene = 0, pressed_list = 0, district_hover = 0;
    static int pressed_index = -1;
    static bool pressed_fov = false;
    // Non-interruptible animation may outlast the final WM_MOUSEMOVE. Retry
    // only the same visible header at the same point until selection is legal.
    static uint32_t pending_header = 0, pending_parent = 0;
    static crackdown::MenuMouseEvent pending_hover;
    if (!visible || crackdown::PcSettingsInputCaptured()) { pressed = pending_header = district_hover = 0; return; }
    if (events.cancel || pressed_scene != scene) { pressed_scene = scene; pressed = pending_header = district_hover = 0; }
    if (events.count) pending_header = 0;
    const uint32_t retry = pending_header;
    if (retry) {
        events.events[events.count++] = pending_hover;
        pending_header = 0;
    }
    const bool district_map = events.count && scene && ui.IdIndex(scene, district_scene) == 0;
    for (unsigned i = 0; i < events.count; ++i) {
        if (TopScene() != scene || crackdown::PcSettingsInputCaptured()) { pressed = 0; break; }
        const auto& event = events.events[i];
        if (event.action == crackdown::MenuMouseAction::Back) { pressed = 0; ui.Key(manager, 0x5801); break; }
        // A shoulder can turn the page mid-drag. The same XUI handle is now
        // another setting, so its release must never become a button press.
        if (pressed && pressed_fov != IsNativeFovSlider(pressed)) pressed = 0;
        if (!pressed || event.action == crackdown::MenuMouseAction::Down) pressed_fov = false;
        if (event.action == crackdown::MenuMouseAction::Move && pressed &&
            ui.Slider(pressed, event.x * width, event.y * height)) continue;
        Hit hit;
        Visit(ui, scene ? scene : root, event.x * width, event.y * height, hit);
        if (retry && (hit.handle != retry || hit.tab_parent != pending_parent)) break;
        if (district_map) {
            // Redundant mouse motion over the old row must not undo a wheel
            // or keyboard step. A click always targets the actual row.
            if (event.action == crackdown::MenuMouseAction::Move && district_hover == hit.handle) continue;
            district_hover = hit.handle;
            DistrictPointer(ui, manager, scene, object, hit.handle, event.x * width, event.y * height,
                            event, pressed, pressed_index);
            if (event.action == crackdown::MenuMouseAction::Up) break;
            continue;
        }
        auto list = ui.List(hit.handle, event.x * width, event.y * height, campaign.skins);
        int step = 0;
        if (const auto target = campaign.Target(ui, list, event.x * width, event.y * height, step)) {
            using Action = crackdown::MenuMouseAction;
            if (!hit.FocusWithin(ui, target)) {
                ui.Invoke(0x826DF800, {target, 0});
                Hit focused;
                if (TopScene() == scene && !crackdown::PcSettingsInputCaptured())
                    Visit(ui, target, 0, 0, focused, false);
                if (!focused.focus) { pressed = 0; break; }
            }
            if (event.action == Action::Move) continue;
            if (event.action == Action::Down) {
                pressed = target; pressed_index = step;
                continue;
            }
            const bool activate = pressed == target && pressed_index == step;
            pressed = 0;
            if (event.action == Action::Wheel) step = event.wheel > 0 ? -1 : 1;
            else if (!activate || !step) continue;
            ui.Key(manager, step < 0 ? 0x5812 : 0x5813);
            break;
        }
        if (!hit.handle || (campaign.skins && list.list == campaign.skins)) {
            if (event.action == crackdown::MenuMouseAction::Up) pressed = 0;
            continue;
        }
        if (hit.tab_parent && event.action != crackdown::MenuMouseAction::Wheel) {
            // A placeholder has no Press handler. Let the native tab selection
            // restore focus to its page, even when the pointer stays on the tab.
            if (event.action == crackdown::MenuMouseAction::Down) { pressed = hit.handle; continue; }
            if (event.action == crackdown::MenuMouseAction::Move && pressed == hit.handle) continue;
            const bool activate = event.action == crackdown::MenuMouseAction::Move || pressed == hit.handle;
            pressed = 0;
            if (!activate) continue;
            const auto result = ui.SelectTab(hit.tab_parent, unsigned(hit.tab_index));
            if (result == NativeUi::TabResult::Transitioning && i + 1 == events.count) {
                pending_header = hit.handle;
                pending_parent = hit.tab_parent;
                pending_hover = {crackdown::MenuMouseAction::Move, event.x, event.y};
            }
            if (result == NativeUi::TabResult::Changed) break;
            continue;
        }
        if (list.list) {
            if (event.action == crackdown::MenuMouseAction::Wheel) {
                pressed = 0; ui.Scroll(list, event.wheel > 0 ? -1 : 1); break;
            }
            if (list.scroll) {
                if (event.action == crackdown::MenuMouseAction::Down) {
                    pressed = hit.handle; pressed_list = list.list; pressed_index = -1;
                }
                if (event.action == crackdown::MenuMouseAction::Up) {
                    const bool same = pressed == hit.handle && pressed_list == list.list;
                    pressed = 0; if (same) ui.Scroll(list, list.scroll); break;
                }
                continue;
            }
            // A click in empty list chrome must not activate the previous selection.
            if (!list.item) { if (event.action == crackdown::MenuMouseAction::Up) pressed = 0; continue; }
            hit.handle = list.item;
            if (int32_t(ui.Invoke(0x826FA8C8, {list.list, 0})) != list.index) {
                if (int32_t(ui.Invoke(0x8269B5D8, {list.list, uint32_t(list.index)})) < 0) { pressed = 0; break; }
                // Selection notifications can close a page or recycle/remove its rows.
                const auto current = ui.List(hit.handle, event.x * width, event.y * height);
                if (TopScene() != scene || crackdown::PcSettingsInputCaptured() ||
                    current.list != list.list || current.item != list.item || current.index != list.index) {
                    pressed = 0; break;
                }
            }
        }
        if (!list.list && ui.SelectOnClick(hit.handle)) {
            using Action = crackdown::MenuMouseAction;
            if (event.action == Action::Down) {
                pressed = hit.handle;
                pressed_list = 0;
                pressed_index = -1;
            }
            // Only a complete click on the same button may reach SetFocus and Press.
            if (event.action != Action::Up) continue;
            if (pressed != hit.handle) { pressed = 0; continue; }
        }
        // Native SetFocus replays loss/gain notifications even for the same handle.
        if (!ui.Invoke(0x826E0418, {hit.handle})) ui.Invoke(0x826DF800, {hit.handle, 0});
        // Focus notifications can change the scene or remove the old control.
        if (TopScene() != scene || crackdown::PcSettingsInputCaptured() || !ui.Control(hit.handle)) {
            pressed = 0; break;
        }
        if (list.item) {
            const auto current = ui.List(hit.handle, event.x * width, event.y * height);
            if (current.list != list.list || current.item != list.item || current.index != list.index ||
                int32_t(ui.Invoke(0x826FA8C8, {list.list, 0})) != list.index) { pressed = 0; break; }
        }
        if (event.action == crackdown::MenuMouseAction::Down) {
            pressed = hit.handle;
            pressed_fov = IsNativeFovSlider(pressed);
            pressed_list = list.list; pressed_index = list.index;
            ui.Slider(pressed, event.x * width, event.y * height);
        }
        if (event.action == crackdown::MenuMouseAction::Up) {
            const uint32_t selected = pressed; pressed = 0;
            if (selected == hit.handle && pressed_list == list.list && pressed_index == list.index &&
                !ui.Slider(hit.handle, event.x * width, event.y * height)) ui.Press(hit.handle);
            break;
        }
        if (event.action == crackdown::MenuMouseAction::Wheel) {
            if (!ui.Slider(hit.handle, event.x * width, event.y * height, event.wheel))
                ui.Key(manager, event.wheel > 0 ? 0x5810 : 0x5811);
            break;
        }
    }
}
