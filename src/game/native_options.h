#pragma once
#include <cstdint>
struct PPCContext;
// Called while the title owns its native UI lock, before pointer input dispatch.
void SyncNativePcOptions(PPCContext& ctx, uint8_t* base);
void CloseNativePcOptions(PPCContext& ctx, uint8_t* base);
bool IsNativeFovSlider(uint32_t handle);
bool IsCheatButton(uint32_t scene, uint32_t handle);
