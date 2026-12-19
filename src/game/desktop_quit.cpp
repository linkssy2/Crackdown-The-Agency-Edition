#include "../common/title_update.h"
#include "../common/native_menu_assets.h"
#include "../common/cheats.h"
#include "native_options.h"
#include "kernel/kernel.h"
#include <bit>

namespace crackdown {
bool RequestDesktopQuit();
}

namespace {
using crackdown::ImageValue;
using crackdown::tu6;
using kernel::R32;

bool Readable(uint32_t at, uint32_t size) {
    if (!at || (at & 3) || at > UINT32_MAX - size || !mem::IsCommitted(at)) return false;
    const uint32_t last = at + size - 1;
    return at / mem::kPage == last / mem::kPage || mem::IsCommitted(last);
}

// 82460250 (TU6 823869A0) returns the menu context. The same +12 field enables Quit and
// Extract in a running game, and Campaign and Time Trials in the front end.
uint32_t MenuContext(uint8_t* base) {
    const uint32_t slot = ImageValue(0x835D3C70, 0x835FB5A0);
    if (!base || base != kernel::g_base || !Readable(slot, 4)) return 0;
    const uint32_t state = R32(slot);
    if (!Readable(state, 16) || R32(state) != ImageValue(0x820E746C, 0x820F04FC)) return 0;
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
        image.entry != ImageValue(0x82745DA8, 0x827CF278)) return 0;
    if (tu6) {
        if (!image.Contains(0x827843BC, 4) || R32(0x82386AB4) != 0x806BB5A0 ||
            R32(0x826F4AF8) != 0x9421FDF0 || R32(0x826F4B68) != 0x8163000C ||
            R32(0x826F4B6C) != 0x2B0B0000 || R32(0x826F4B80) != 0x38AA5250 ||
            R32(0x826F4B88) != 0x48027611 || R32(0x826F525C) != 0x4801C2ED ||
            R32(0x826F5280) != 0x38600001 || R32(0x82723304) != 0x4BFFF965 ||
            R32(0x82722C78) != 0x388007E0 || R32(0x82723168) != 0x388007D3) return 0;
    } else if (!image.Contains(0x82678798, 4) || R32(0x82460358) != 0x806B3C70 ||
        R32(0x82678390) != 0x8163000C || R32(0x82678394) != 0x2B0B0000 ||
        R32(0x826783A8) != 0x38AA8768 || R32(0x826783B0) != 0x4801E399 ||
        R32(0x82678774) != 0x48014BA5 || R32(0x82678798) != 0x38600001) return 0;
    return state;
}

uint32_t FrontEnd(uint8_t* base) {
    const uint32_t state = MenuContext(base);
    return state && !R32(state + 12) ? state : 0;
}

uint32_t ButtonHandle(uint32_t page, uint32_t offset) {
    if (!Readable(page, offset + 4) || R32(page) != ImageValue(0x820E61E8, 0x820F1048)) return 0;
    const uint32_t wrapper = R32(page + offset);
    return Readable(wrapper, 8) ? R32(wrapper + 4) : 0;
}

bool ConstructorFrame(const PPCContext& ctx) {
    const uint32_t size = ImageValue(368, 528);
    if (ctx.r[31] > UINT32_MAX || ctx.r[1] < mem::kStackBase + 1024 ||
        ctx.r[1] > mem::kStackEnd - size || (ctx.r[1] & 15)) return false;
    const uint32_t sp = uint32_t(ctx.r[1]);
    return Readable(sp - 1024, 1028) && R32(sp) == sp + size;
}

bool MenuScene(uint32_t scene) {
    return Readable(scene, 364) && R32(scene) == ImageValue(0x820E691C, 0x820F10F4);
}

uint32_t ActiveScene() {
    const uint32_t slot = crackdown::SceneManagerSlot();
    if (!Readable(slot, 4)) return 0;
    const uint32_t manager = R32(slot);
    if (!Readable(manager, 48)) return 0;
    const uint32_t begin = R32(manager + 40), end = R32(manager + 44);
    if (!begin || end <= begin || (end - begin) % 12 || end - begin > 128 * 12 ||
        !Readable(end - 4, 4)) return 0;
    const uint32_t scene = R32(end - 4);
    // 82677B2C (TU6 826F3FE4) stores the second tab's controller at scene + 172.
    return MenuScene(scene) ? scene : 0;
}

template<size_t N>
void PutText(uint32_t at, const char16_t (&text)[N]) {
    static_assert(N * sizeof(char16_t) <= 64);
    for (uint32_t i = 0; i < N; ++i) kernel::W16(at + i * 2, text[i]);
}
}

void EnableDesktopQuit(PPCContext& ctx, uint8_t* base) {
    if (ctx.r[11] || !ctx.r[3] || ctx.r[3] != FrontEnd(base) || !ConstructorFrame(ctx)) return;
    const uint32_t handle = ButtonHandle(uint32_t(ctx.r[31]), 16), sp = uint32_t(ctx.r[1]);
    if (!handle) return;

    // XUI SetText copies synchronously. Keep its scratch text and the two
    // native calls out of the original constructor's frame and register file.
    PPCContext call = ctx;
    call.r[1] = sp - 160;
    kernel::W32(sp - 160, sp);
    PutText(sp - 64, u"Quit To Desktop");
    if (int32_t(kernel::CallGuest(call, ImageValue(0x8269BA98, 0x827232D8), {handle, sp - 64})) < 0 ||
        int32_t(kernel::CallGuest(call, ImageValue(0x826FA9E0, 0x82723108), {handle, 1})) < 0) return;
    // Only the local comparison changes. The title installs its own press
    // callback and reads the real context again for every subsequent row.
    ctx.r[11] = 1;
}

void HideFrontDownloads(PPCContext& ctx, uint8_t* base) {
    // The same tab is constructed at the front end and during pause.
    // Only the desktop quit hooks depend on the absence of a running game.
    const uint32_t state = MenuContext(base);
    if (!state || !ConstructorFrame(ctx)) return;
    if (!R32(state + 12)) crackdown::new_campaign = true;
    if (tu6) {
        if (R32(0x826F4EAC) != 0x917F0028 || R32(0x826F4FB4) != 0x817F0028 ||
            R32(0x826F4FBC) != 0x4802E14D || R32(0x826F50B0) != 0x38A0036D ||
            R32(0x827843B0) != 0x4BF9EB09 || R32(0x82722ED0) != 0x38800012 ||
            R32(0x8276AD54) != 0xC00B0030 || R32(0x8276ADB4) != 0xD0030030) return;
    } else if (!kernel::LoadedImage().Contains(0x826E1B5C, 4) ||
        R32(0x82678604) != 0x817F0020 ||
        R32(0x8267860C) != 0x480823D5 || R32(0x8269B840) != 0x48042411 ||
        R32(0x826E1AFC) != 0xC00B0030 || R32(0x826E1B5C) != 0xD0030030) return;
    const uint32_t page = uint32_t(ctx.r[31]), sp = uint32_t(ctx.r[1]);
    const uint32_t campaign = ButtonHandle(page, 24), trials = ButtonHandle(page, 28);
    const uint32_t dlc = ButtonHandle(page, ImageValue(32, 40));
    if (!campaign || !trials || !dlc || ctx.r[3] != dlc) return;
    // This row already has authored navigation, hit testing and focus hints in
    // both menus. The same asset guard enables interception of its press.
    if (crackdown::NativeMenuAssetsReady() &&
        R32(ImageValue(0x82678C40, 0x826F5728)) == 0x7D8802A6 &&
        R32(ImageValue(0x82678C68, 0x826F5750)) == ImageValue(0x38800043, 0x38800048) &&
        R32(ImageValue(0x82678C6C, 0x826F5754)) == ImageValue(0x4BFAFCAD, 0x4BFA666D) &&
        kernel::LoadedImage().Contains(ImageValue(0x826EF040, 0x827782A8), 4) &&
        R32(ImageValue(0x826EEFF0, 0x82778258)) == 0xFFE00890 &&
        R32(ImageValue(0x826EEFF8, 0x82778260)) == 0xFFC01090 &&
        R32(ImageValue(0x826EF000, 0x82778268)) == 0x807E0000 &&
        R32(ImageValue(0x826EF040, 0x827782A8)) == ImageValue(0x4BFE2121, 0x4BFE2311)) {
        PPCContext call = ctx;
        call.r[1] = sp - 160;
        kernel::W32(sp - 160, sp);
        PutText(sp - 64, u"Cheats");
        if (int32_t(kernel::CallGuest(call, ImageValue(0x8269BA98, 0x827232D8), {dlc, sp - 64})) >= 0) {
            ctx.r[4] = 1;
            return;
        }
    }
    // Bottom to top. TU6 optionally inserts CheatMode and StreetRacing.
    // Move the controls themselves so XUI hit testing follows the buttons.
    uint32_t rows[5] = {dlc};
    uint32_t count = 1;
    if (tu6) {
        if (ButtonHandle(page, 16) == dlc || ButtonHandle(page, 20) == dlc) return;
        for (uint32_t offset : {36u, 32u}) {
            if (!R32(page + offset)) continue;
            rows[count++] = ButtonHandle(page, offset);
        }
    }
    rows[count++] = trials;
    rows[count++] = campaign;
    for (uint32_t i = 1; i < count; ++i)
        if (!rows[i] || rows[i] == dlc) return;

    PPCContext call = ctx;
    call.r[1] = sp - 160;
    kernel::W32(sp - 160, sp);
    auto invoke = [&](uint32_t fn, uint32_t handle, uint32_t arg) {
        return int32_t(kernel::CallGuest(call, fn, {handle, arg})) >= 0;
    };
    const uint32_t show = ImageValue(0x8269B820, 0x82784390);
    const uint32_t set = ImageValue(0x826E1B20, 0x8276AD78);
    // Five XYZ vectors fit in the private 64-byte scratch area. The tab
    // animates opacity only. Keep Extract and Quit anchored above the tabs.
    auto position = [sp](uint32_t i) { return sp - 64 + 12 * i; };
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t at = position(i);
        if (!invoke(ImageValue(0x826E1AC0, 0x8276AD18), rows[i], at) ||
            R32(at) != std::bit_cast<uint32_t>(515.f) ||
            R32(at + 4) != std::bit_cast<uint32_t>(448.6f - 38.f * i) || R32(at + 8)) return;
    }
    if (!invoke(show, dlc, 0)) return;
    for (uint32_t i = 1; i < count; ++i) {
        if (!invoke(set, rows[i], position(i - 1))) {
            while (--i) invoke(set, rows[i], position(i));
            invoke(show, dlc, 1);
            return;
        }
    }
    ctx.r[4] = 0; // Keep SetEnable. Native navigation skips hidden rows at 826DFB74.
}

bool IsCheatButton(uint32_t scene, uint32_t handle) {
    return scene && handle && scene == ActiveScene() &&
        handle == ButtonHandle(R32(scene + 172), ImageValue(32, 40)) && MenuContext(kernel::g_base);
}

bool ActivateDesktopQuit(PPCContext& ctx, uint8_t* base) {
    if (!FrontEnd(base)) return false;
    const uint32_t scene = ActiveScene();
    if (!scene || ctx.r[3] != R32(scene + 172) || !ButtonHandle(uint32_t(ctx.r[3]), 16)) return false;
    // A failed post must not enter the in-game save/quit confirmation.
    if (!crackdown::RequestDesktopQuit()) LOGE("Crackdown desktop quit request failed");
    return true;
}

bool DesktopQuitHint(PPCContext& ctx, uint8_t* base) {
    // TU6 passes the string table in r3 and the hint ID in r4. The alternate
    // Quit hint (2064) uses the same control and branch at 826F4FE4.
    const auto id = ctx.r[tu6 ? 4 : 3];
    const bool cheats = id == 877 && crackdown::NativeMenuAssetsReady();
    if (cheats ? !MenuContext(base) : ((id != 878 && !(tu6 && id == 2064)) || !FrontEnd(base))) return false;
    if (!ctx.r[29] ||
        R32(ImageValue(0x8265DBF8, 0x826D7A68)) != ImageValue(0x4BD24331, 0x4BCEA1F9) ||
        ctx.r[1] < mem::kStackBase || ctx.r[1] > mem::kStackEnd - 304 || (ctx.r[1] & 15)) return false;
    // On Back, XUI restores the parent hint before removing the child scene.
    // Validate the hint owner directly. Presses still require the active scene.
    const uint32_t scene = cheats ? uint32_t(ctx.r[28]) - 272 : ActiveScene(), sp = uint32_t(ctx.r[1]);
    if (!MenuScene(scene) || ctx.r[28] != scene + 272 ||
        ctx.r[29] != ButtonHandle(R32(scene + 172), cheats ? ImageValue(32, 40) : 16) ||
        !Readable(sp, 304) || R32(sp) != sp + 304) return false;
    // This branch constructs its string at +176. The two other branches'
    // temporaries at +112 and +144 are dead here, up to the copy at 8265DC04.
    if (cheats) PutText(sp + 112, u"Toggle offline Agent powers");
    else PutText(sp + 112, u"Exit Crackdown to the desktop");
    ctx.r[3] = sp + 112;
    return true;
}
