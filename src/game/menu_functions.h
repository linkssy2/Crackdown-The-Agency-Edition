#pragma once
#include "../common/title_update.h"
#include <cstdint>

namespace crackdown {
// Original XUI entrypoints used by native_options and menu_mouse.
// Callers compare some disc identifiers before dispatch, so translate at the call boundary.
inline uint32_t MenuFunction(uint32_t disc) {
    if (!tu6) return disc;
    switch (disc) {
        case 0x8261C1E0: return 0x8268FDD8;
        case 0x82678C40: return 0x826F5728;
        case 0x8269B5D8: return 0x82722DC8;
        case 0x8269B820: return 0x82784390;
        case 0x8269BA98: return 0x827232D8;
        case 0x826D86C8: return 0x82761AD0;
        case 0x826D9790: return 0x82762B98;
        case 0x826D9D08: return 0x82763110;
        case 0x826DDE80: return 0x82AF9CF8;
        case 0x826DF800: return 0x82768A58;
        case 0x826E0418: return 0x82769670;
        case 0x826E18B8: return 0x8276AB10;
        case 0x826E1928: return 0x8276AB80;
        case 0x826E1998: return 0x8276ABF0;
        case 0x826E1A78: return 0x8276ACD0;
        case 0x826E1B20: return 0x8276AD78;
        case 0x826E1CA8: return 0x8276AF00;
        case 0x826E1D00: return 0x8276AF58;
        case 0x826E3E88: return 0x82784320;
        case 0x826EEFD0: return 0x82778238;
        case 0x826F4C30: return 0x8277DE98;
        case 0x826F89F0: return 0x82781C58;
        case 0x826F9E48: return 0x827830F8;
        case 0x826FA440: return 0x82722E10;
        case 0x826FA4D0: return 0x827837A8;
        case 0x826FA690: return 0x82783968;
        case 0x826FA8C8: return 0x82783B50;
        case 0x826FA9E0: return 0x82723108;
        default: return 0;
    }
}
}  // namespace crackdown
