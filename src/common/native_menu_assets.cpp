#include "native_menu_assets.h"
#include "native_menu_manifest.h"
#include "app/app.h"
#include "kernel/kernel.h"
#include "core/log.h"
#include <atomic>
#include <fstream>
#include <algorithm>
#include <mutex>
#include <set>
#include <vector>

namespace crackdown {
namespace {
std::atomic<bool> assets_ready{false};
std::mutex initialization;
constexpr NativeMenuPackage kFreeForAllMenu{"Scene_CommonDLC.xzp", 15809825, "528ad92146dcc8fcc5a9f84e4c001e061f4bb5dc"};

bool Verified(const std::filesystem::path& path, const NativeMenuPackage& package) {
    if (std::filesystem::is_symlink(path)) return false;
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream || stream.tellg() != std::streamoff(package.size)) return false;
    std::vector<uint8_t> bytes(package.size);
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()));
    return stream && app::Sha1(bytes) == package.sha1;
}
}
bool NativeMenuAssetsReady() { return assets_ready.load(std::memory_order_acquire); }

// Free-For-All replaces the controller page, list style and Options tab.
// XUI opens its archive synchronously. The title's asynchronous digest pass
// and XAM's cache verification must both keep reading the supplied bytes.
void MountFreeForAllMenus(const std::string& folder) {
    if (!NativeMenuAssetsReady()) return;
    try {
        const auto sidecar = app::StorageDir() / "native-menus" / kFreeForAllMenu.path;
        if (!Verified(sidecar, kFreeForAllMenu)) {
            LOGE("native settings: missing or invalid Free-For-All menus; retaining original DLC controls");
            return;
        }
        const auto original = std::filesystem::path(folder) / "XUIFrontEnd" / kFreeForAllMenu.path;
        kernel::MountSynchronousReadOverlay(original.string(), sidecar.string());
        LOGR("native settings: verified Free-For-All XUI menus mounted");
    } catch (const std::exception& error) {
        LOGE("native settings: retaining original DLC controls (%s)", error.what());
    }
}

void InitializeNativeMenuAssets() {
    std::lock_guard lock(initialization);
    if (NativeMenuAssetsReady()) return;
    const auto folder = app::StorageDir() / "native-menus";
    try {
        for (const auto& package : kNativeMenuPackages) {
            if (!Verified(folder / package.path, package)) {
                LOGE("native settings: integrity check failed for %s; retaining original menus", package.path);
                return;
            }
        }
        // Reject leftovers from older recipes before mounting any package.
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (entry.is_symlink()) {
                LOGE("native settings: linked sidecar entry rejected; retaining original menus");
                return;
            }
            if (entry.is_directory()) continue;
            const auto relative = entry.path().lexically_relative(folder).generic_string();
            if (relative == "manifest.json") continue; // Build receipt, never used by XUI.
            // Desktop file managers can leave metadata alongside verified XUI files.
            const auto name = entry.path().filename();
            if (entry.is_regular_file() && (name == ".directory" || name == ".DS_Store" ||
                    name == "desktop.ini" || name == "Thumbs.db")) continue;
            if (relative == kFreeForAllMenu.path && entry.is_regular_file()) continue; // Validated only for that pack.
            if (!entry.is_regular_file() || std::none_of(std::begin(kNativeMenuPackages), std::end(kNativeMenuPackages),
                    [&](const auto& package) { return relative == package.path; })) {
                LOGE("native settings: unexpected sidecar entry %s; retaining original menus", relative.c_str());
                return;
            }
        }
        // TU6 enumerates GameStrings*.str in Local/<locale>. A root overlay
        // masks those directories with the sidecars' partial language trees.
        std::set<std::filesystem::path> menus;
        for (const auto& package : kNativeMenuPackages)
            menus.insert(std::filesystem::path(package.path).parent_path());
        for (const auto& menu : menus)
            kernel::MountDiscOverlay(menu.generic_string(), (folder / menu).string());
        assets_ready.store(true, std::memory_order_release);
        LOGR("native settings: verified %zu native XUI sidecars mounted", std::size(kNativeMenuPackages));
    } catch (const std::exception& error) {
        LOGE("native settings: sidecars unavailable (%s); retaining original menus", error.what());
    }
}
}
