#pragma once
#include <cstdint>

struct PPCContext;
bool InitializeCoopCache(PPCContext& ctx, uint8_t* base);
bool CommitCoopCache(PPCContext& ctx, uint8_t* base);

namespace crackdown {
void ShutdownCoopCache();
}
