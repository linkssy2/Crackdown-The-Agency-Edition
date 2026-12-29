#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <stdexcept>

#include "app/app.h"
#include "core/log.h"
#include "pc_save.h"

namespace crackdown {
namespace {
namespace fs = std::filesystem;

std::string Text(const fs::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

void WritableDirectory(const fs::path& path) {
    fs::create_directories(path);
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot write portable save folder " + Text(path) +
            " (Windows error " + std::to_string(GetLastError()) + ").");
    CloseHandle(handle);
#else
    if (access(path.c_str(), W_OK | X_OK) != 0)
        throw std::runtime_error("Cannot write portable save folder " + Text(path));
#endif
}
}  // namespace

// Match Condemned's portable layout and fail before boot; never migrate or silently use another save folder.
bool SelectPcSaveDirectory(const fs::path& portable, fs::path& selected, std::string& error) {
    error.clear();
    try {
        const fs::path game = fs::canonical(app::StorageDir());
        const fs::path expected = game / (app::Instance() > 1 ? L"hdd" + std::to_wstring(app::Instance()) : L"hdd");
        const fs::path target = fs::weakly_canonical(portable);
        const fs::path content = target / L"hdd" / L"Content";
        if (target != expected || fs::weakly_canonical(content) != content)
            throw std::runtime_error("Portable saves must remain inside the game folder; an outside path or folder redirect was rejected.");
        // Boot accepts a native narrow path; reject a conversion that would choose a different folder.
        if (fs::path(target.string()) != target)
            throw std::runtime_error("This game-folder path cannot be represented by the runtime.");
        WritableDirectory(target);
        WritableDirectory(content);
        selected = target;
        LOGR("PC saves: portable data=%s content=%s", Text(target).c_str(), Text(content).c_str());
        return true;
    } catch (const std::exception& failure) {
        error = std::string(failure.what()) + " No alternate save location was used. Restore access to the game folder and try again.";
        LOGE("PC saves: %s", error.c_str());
        return false;
    }
}
}  // namespace crackdown
