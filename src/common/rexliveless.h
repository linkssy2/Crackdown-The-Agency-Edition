#pragma once
#include <filesystem>

namespace crackdown {
void InitGuide(const std::filesystem::path& profile);
void DrawGuide();
void ShutdownGuide();
}
