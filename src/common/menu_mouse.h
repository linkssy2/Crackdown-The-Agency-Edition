#pragma once
#include <array>
#include <cstdint>

namespace crackdown {
enum class MenuMouseAction { Move, Down, Up, Back, Wheel };
struct MenuMouseEvent {
    MenuMouseAction action = MenuMouseAction::Move;
    float x = 0, y = 0; // normalized content viewport, excluding present bars
    int wheel = 0;
};
struct MenuMouseEvents {
    std::array<MenuMouseEvent, 32> events{};
    unsigned count = 0;
    bool cancel = false;
};
bool NativeMenuMouseMessage(void* window, uint32_t message, uintptr_t key, intptr_t flags);
bool NativeMenuMouseVisible();
void PublishNativeMenuMouse(bool visible);
MenuMouseEvents TakeNativeMenuMouse();
}
