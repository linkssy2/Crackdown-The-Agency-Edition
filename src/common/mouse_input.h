#pragma once
#include <cstdint>
namespace crackdown {
uint64_t InputTicks();
struct MouseLook { float x = 0, y = 0; };
void InitializePcInput(void* window);
bool MouseInputMessage(uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result);
void MarkGameplayInput(bool driving);  // verified native player-input update, independent of camera mode
bool SynchronizedLook(const uint8_t* base);
MouseLook ConsumeMouseLook();  // radians; positive raw X right, raw Y down
void SetMouseMenuVisible(bool visible);
bool MouseMenuVisible();
bool MouseButtonsAllowed();
bool GameplayInputActive();
bool VehicleInputActive();
}
