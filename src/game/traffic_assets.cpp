#include "population_traffic.h"
#include "../common/graphics_quality.h"
#include "app/app.h"
#include "kernel/kernel.h"

#include <filesystem>
#include <fstream>

namespace crackdown::traffic {
namespace {
// The original loader opens the combined crowd archive once. Only its
// saloon and van LOD4 mesh/texture pairs point at converted LOD3 surfaces.
bool MountTraffic() {
    namespace fs = std::filesystem;
    const auto& image = kernel::LoadedImage();
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 ||
        image.entry != ImageValue(0x82745DA8, 0x827CF278)) return false;
    const auto folder = app::StorageDir() / "max-traffic";
    if (!fs::is_directory(folder) || fs::is_symlink(folder)) return false;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.path().filename() != "crowdConcat.ccf" || entry.is_symlink() ||
            !entry.is_regular_file() || entry.hard_link_count() != 1) return false;
    }
    std::vector<uint8_t> bytes;
    if (!kernel::ReadGameFile("game:/crowd/crowdConcat.ccf", bytes, 84344) ||
        app::Sha1(bytes) != "25fec2bdb9fd543814c4d5ea2beb68db3da7e59f") return false;
    std::ifstream file(folder / "crowdConcat.ccf", std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != 663632) return false;
    bytes.resize(663632);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) ||
        app::Sha1(bytes) != "9f3d922d852b36d626872e50851d55055f40f5d7") return false;
    kernel::MountDiscOverlay("crowd", folder.string());
    return true;
}
}

void InitializeTrafficAssets() {
    if (DistantCarsLevel() != 2 || ViewDistanceLevel() != 2) return;
    try {
        if (MountTraffic()) {
            LOGR("Crackdown Max traffic: mounted LOD3 saloon and van in distant mesh slots");
            return;
        }
    } catch (const std::exception& error) {
        LOGE("Crackdown Max traffic: %s", error.what());
    }
    LOGR("Crackdown Max traffic: retaining original crowd archive");
}
}
