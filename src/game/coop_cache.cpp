#include "../common/title_update.h"
#include "coop_cache.h"
#include "kernel/kernel.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef CreateSymbolicLink
#endif

namespace {
namespace fs = std::filesystem;
constexpr char kLink[] = R"(\??\cache:)";
std::mutex cache_lock;
fs::path session;
bool stopping = false;

bool OriginalCalls(uint8_t* base) {
    const auto& image = kernel::LoadedImage();
    if (!base || base != kernel::g_base || image.title_id != 0x4D5307DC ||
        image.base != 0x82000000 || image.entry != crackdown::ImageValue(0x82745DA8, 0x827CF278)) return false;
    constexpr struct { uint32_t pc, word, updated_pc, updated_word; } checks[] = {
        {0x8232387C, 0x3CA00001, 0x823578A8, 0x3CA00001},
        {0x82323880, 0x3C800001, 0x823578AC, 0x3C800001},
        {0x82323884, 0x38600001, 0x823578B0, 0x38600001},
        {0x82323888, 0x48421F61, 0x823578B4, 0x48477405},
        {0x8232388C, 0x2B030000, 0x823578B8, 0x2B030000},
        {0x82323890, 0x409A0010, 0x823578BC, 0x409A0010},
        {0x8232389C, 0x996A3F9A, 0x823578C8, 0x996AB445},
        {0x8253EF54, 0x917F0058, 0x825A8E5C, 0x917F0058},
        {0x8253EF58, 0x482068C9, 0x825A8E60, 0x48225E91},
        {0x8253EF5C, 0x3D6082C6, 0x825A8E64, 0x3D60830E},
        {0x82745810, 0x4BFFFC49, 0x827CECE0, 0x4BFFFC49},
        {0x82745830, 0x816B2998, 0x827CED00, 0x816B5F18},
    };
    for (const auto& check : checks) {
        const auto pc = crackdown::ImageValue(check.pc, check.updated_pc);
        if (!image.Contains(pc, 4) || kernel::R32(pc) != crackdown::ImageValue(check.word, check.updated_word)) return false;
    }
    return true;
}

bool LocalFolder(const fs::path& path) {
#ifdef _WIN32
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#endif
    return path.is_absolute() && fs::is_directory(path) && !fs::is_symlink(path) &&
           fs::canonical(path) == path;
}

std::string Device() {
    return R"(\Device\Harddisk0\Cache0\)" + session.filename().string();
}

// Verify the drive name through the same resolver as the title's file opens.
bool Mounted() {
    if (!LocalFolder(session) || kernel::QuerySymbolicLink(kLink) != Device()) return false;
    const auto name = session.filename().string();
    std::vector<uint8_t> bytes;
    return kernel::ReadGameFile("cache:/volume.id", bytes, name.size()) &&
           std::string(bytes.begin(), bytes.end()) == name;
}

void Unmount() try {
    if (session.empty()) return;
    const bool owned = Mounted();
    // Streaming can retain open files until process exit. Release only this
    // verified volume so Windows can remove it while the title shuts down.
    if (owned) kernel::CloseFilesIn(session.string());
    if (kernel::QuerySymbolicLink(kLink) == Device()) kernel::DeleteSymbolicLink(kLink);
    fs::path path;
    path.swap(session);
    // Only the verified fresh session, never Cache0 or an unknown directory.
    if (owned) fs::remove_all(path);
    else if (LocalFolder(path)) fs::remove(path);  // empty folder from a failed mount
} catch (const std::exception&) {
    LOGE("Crackdown local cache: temporary folder cleanup incomplete");
}

uint32_t Mount() {
    if (stopping || !session.empty()) return 87;
    if (!kernel::QuerySymbolicLink(kLink).empty()) return 183;
    const auto root = fs::path(kernel::DataDir()) / "cache0";
    if (!LocalFolder(root)) return 3;
    // Both Scene packages, loading video and the disc's .resblockc cache.
    if (fs::space(root).available < 160ull * 1024 * 1024) return 112;
    const auto name = "Crackdown-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    auto path = root / name;
    if (!fs::create_directory(path)) return 183;
    session.swap(path);
    if (!LocalFolder(session)) return 5;
    std::ofstream probe(session / "volume.id", std::ios::binary);
    probe << name;
    probe.close();
    if (!probe || !kernel::CreateSymbolicLink(kLink, Device()) || !Mounted()) return 5;
    return 0;
}
}  // namespace

// Replace just the title's XDK disk cache setup. The original code at
// 8232388C tests the result and owns the hard-drive flag and all menu checks.
bool InitializeCoopCache(PPCContext& ctx, uint8_t* base) {
    if (ctx.r[3] != 1 || ctx.r[4] != 0x10000 || ctx.r[5] != 0x10000 || !OriginalCalls(base)) return false;
    std::lock_guard lock(cache_lock);
    ctx.r[3] = 5;
    if (!session.empty()) return true;
    try {
        ctx.r[3] = Mount();
    } catch (const std::exception&) {
        LOGE("Crackdown local cache: storage unavailable");
    }
    if (ctx.r[3]) Unmount();
    LOGR("Crackdown local cache: mount status=%u", uint32_t(ctx.r[3]));
    return true;
}

// Called after the title joins each copy worker. The host writes ordinary
// files and closes them before this call. There is no deferred partition
// metadata to commit, and the second batch still needs the mounted volume.
bool CommitCoopCache(PPCContext& ctx, uint8_t* base) {
    if (!OriginalCalls(base)) return false;
    std::lock_guard lock(cache_lock);
    if (stopping || session.empty()) return false;
    ctx.r[3] = 5;
    try {
        if (Mounted()) ctx.r[3] = 0;
    } catch (const std::exception&) {
        LOGE("Crackdown local cache: volume check failed");
    }
    LOGR("Crackdown local cache: commit status=%u", uint32_t(ctx.r[3]));
    return true;
}

void crackdown::ShutdownCoopCache() {
    std::lock_guard lock(cache_lock);
    stopping = true;
    Unmount();
}
