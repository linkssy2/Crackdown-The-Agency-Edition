#pragma once
#include "pc_settings.h"
namespace crackdown {
bool SettingsMessage(void* window, uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result);
void UpdatePcInterface(double fps);
void SettingsWindow(void* window);
}
