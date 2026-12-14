#pragma once
#include <cstdint>

namespace input { struct Pad; }

namespace crackdown {
#ifndef _WIN32
void InitializeInputKeyNames();
#endif
bool KeyboardMessage(void* window, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void KeyboardPad(int port, input::Pad& pad, bool consume);
int KeyboardPickupPort();
// Configured aim action in the last consuming keyboard/mouse poll, before controller merging.
bool KeyboardAimActive(int user = -1);  // native callers supply their verified user index
bool KeyboardPointing(int user);
}
