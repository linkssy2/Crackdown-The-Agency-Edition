#pragma once
#include <filesystem>
#include <string>

namespace crackdown {
bool SelectPcSaveDirectory(const std::filesystem::path& portable,
                           std::filesystem::path& selected, std::string& error);
}
