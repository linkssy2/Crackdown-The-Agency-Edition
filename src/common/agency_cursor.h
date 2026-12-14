#pragma once
#include <cstdint>
namespace crackdown {
void InitializeAgencyCursor();
void DestroyAgencyCursor();
bool AgencyCursorMessage(uint32_t message, intptr_t flags, intptr_t* result, bool hidden);
}
