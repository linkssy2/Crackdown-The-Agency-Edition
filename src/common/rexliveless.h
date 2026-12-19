#pragma once
#include <filesystem>

namespace crackdown {
void InitGuide(const std::filesystem::path& profile);
void DrawGuide();
bool OfflineProfile();
void ShutdownGuide();
}
