#pragma once
#include "input_bindings.h"
#include <atomic>
#include <string_view>

namespace crackdown {
// Private characters in the local HUD font overlay. A binding is the glyph
// index, so rebinding never invalidates an atlas or requires a font reload.
inline constexpr char16_t kPromptBase = 0xE000;
inline constexpr uint32_t kPromptMouse = 255, kPromptWasd = 256, kPromptArrows = 257, kPromptWheel = 258;
inline std::atomic<bool> pc_prompt_images{false};
void InitializePromptIcons();

// Only the physical report, before keyboard, mouse or replay input is merged.
// A held button, a return to centre or idle stick noise must not steal focus.
inline std::atomic<bool> pc_prompts{true};
inline void NotePcInput() {
    if (!pc_prompts.load(std::memory_order_relaxed)) pc_prompts.store(true, std::memory_order_relaxed);
}
inline void NotePromptPad(const input::Pad& pad, input::Pad& last) {
    auto moved = [](int value, int prior, int dead, int delta) {
        return std::abs(value) > dead && (std::abs(prior) <= dead || (value < 0) != (prior < 0) ||
                                           std::abs(value) > std::abs(prior) + delta);
    };
    if ((pad.buttons & ~last.buttons) ||
        moved(pad.left_trigger, last.left_trigger, 30, 8) || moved(pad.right_trigger, last.right_trigger, 30, 8) ||
        moved(pad.lx, last.lx, 9000, 1600) || moved(pad.ly, last.ly, 9000, 1600) ||
        moved(pad.rx, last.rx, 9000, 1600) || moved(pad.ry, last.ry, 9000, 1600))
        pc_prompts.store(false, std::memory_order_relaxed);
    last = pad;
}

inline std::string KeycapName(uint32_t key) {
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return std::string(1, char(key));
    switch (key) {
        case 0: return "Unbound";
        case 1: return "LMB";
        case 2: return "RMB";
        case 4: return "MMB";
        case 5: return "M4";
        case 6: return "M5";
        case 8: return "Bksp";
        case 13: return "Enter";
        case 32: return "Space";
        case 37: return "Left";
        case 38: return "Up";
        case 39: return "Right";
        case 40: return "Down";
    }
    auto name = InputKeyName(key);
    // A remapped punctuation key must not inject another native markup token.
    if (name.empty() || name.find_first_not_of(" -_+./0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") !=
        std::string::npos) {
        if (key == 0xbc) return ",";
        if (key == 0xba) return ";";
        if (key == 0xde) return "'";
        return "Key " + std::to_string(key);
    }
    return name;
}

inline std::u16string PromptLabel(std::u16string_view tag, const InputPreferences& keys, bool images) {
    auto icon = [](uint32_t index) { return std::u16string(1, char16_t(kPromptBase + index)); };
    auto key = [&](unsigned i) {
        const auto value = keys.keys[i];
        if (images) return icon(BindableKey(value) ? value : 0);
        const auto name = KeycapName(value);
        return std::u16string(name.begin(), name.end());
    };
    constexpr std::u16string_view buttons[] = {
        u"S",u"A",u"B",u"X",u"Y",u"BACK",u"LB",u"RB",u"LS",u"RS",u"DU",u"DD",u"DL",u"DR",
        u"LU",u"LD",u"LL",u"LR",u"RU",u"RD",u"RL",u"RR",u"LT",u"RT"
    };
    static_assert(std::size(buttons) == std::size(kBindings));
    for (unsigned i = 0; i < std::size(buttons); ++i) if (buttons[i] == tag) return key(i);
    if (tag == u"R" && keys.mouse_look) return images ? icon(kPromptMouse) : u"Mouse";
    if (tag == u"D" && keys.keys[10] == 38 && keys.keys[11] == 40 &&
        keys.keys[12] == 37 && keys.keys[13] == 39) return images ? icon(kPromptArrows) : u"Arrows";
    if (images && tag == u"L" && keys.keys[14] == 'W' && keys.keys[15] == 'S' &&
        keys.keys[16] == 'A' && keys.keys[17] == 'D') return icon(kPromptWasd);
    if (tag == u"L" || tag == u"R" || tag == u"D") {
        const unsigned i = tag == u"L" ? 14 : tag == u"R" ? 18 : 10;
        const auto up = key(i), left = key(i+2), down = key(i+1), right = key(i+3);
        const auto separator = up.size()+left.size()+down.size()+right.size() == 4 ? u"" : u"/";
        return up+separator+left+separator+down+separator+right;
    }
    if (tag.size()==3 && (tag[0]==u'L' || tag[0]==u'R' || tag[0]==u'D') &&
        (tag[1]==u'U' || tag[1]==u'D') && (tag[2]==u'L' || tag[2]==u'R')) {
        const unsigned i = tag[0]==u'L' ? 14 : tag[0]==u'R' ? 18 : 10;
        return key(i + (tag[1]==u'D')) + u"+" + key(i+2 + (tag[2]==u'R'));
    }
    return {};
}

// Replace only complete button tags. The native parser still owns all other
// markup, line breaks, localization, wrapping, scaling and animation.
inline std::u16string PcPromptText(std::u16string_view source, const InputPreferences& keys) {
    const bool images = pc_prompt_images.load(std::memory_order_acquire);
    std::u16string text;
    auto append = [&](const std::u16string& label) {
        if (!images) text += u'[';
        text += label;
        if (!images) text += u']';
    };
    if (source == u"<B> Swap Weapons" || source == u"<X> Swap Weapons") {
        append(images ? std::u16string(1, char16_t(kPromptBase + kPromptWheel)) : u"Wheel");
        text.append(source.substr(3));
        return text;
    }
    // These English instructions spell out START without a button tag.
    if (source.starts_with(u"Press START to ") || source.starts_with(u"PRESS START TO ")) {
        text = source.substr(0,6);
        append(PromptLabel(u"S", keys, images));
        text.append(source.substr(11));
        return text;
    }
    size_t start = 0;
    for (auto at = source.find(u'<'); at != source.npos; at = source.find(u'<', at+1)) {
        const auto end = source.substr(at, 6).find(u'>');
        if (end == source.npos) continue;
        auto tag = source.substr(at+1, end-1);
        if (tag == u"B" && keys.keys[4] && (source.starts_with(u"Hold <B> Pick Up / Drop ") ||
            source == u"Press and hold <B> when standing beside an object to pick it up")) tag = u"Y";
        // The same L icon is used for the stick as a direction and as a click.
        if (tag == u"L" && source == u"Press <L> to switch between crouching and standing") tag = u"LS";
        const auto label = PromptLabel(tag, keys, images);
        if (label.empty()) continue;
        text.append(source.substr(start, at-start));
        append(label);
        at += end;
        start = at+1;
    }
    if (!text.empty()) text.append(source.substr(start));
    return text;
}
}
