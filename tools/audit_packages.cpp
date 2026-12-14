#include "xex/package.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: audit_packages <Crackdown STFS package>...\n");
        return 2;
    }
    for (int i = 1; i < argc; ++i) {
        xex::PackageInfo info;
        if (!xex::ReadPackageInfo(argv[i], info) || info.title_id != 0x4D5307DC ||
            (info.content_type != xex::kMarketplaceContent && info.content_type != xex::kInstallerContent)) {
            std::fprintf(stderr, "%s: unsupported package header/title/type\n", argv[i]);
            return 1;
        }
        std::ifstream input(argv[i], std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
        xex::Package package;
        std::string error;
        if (input.bad() || !package.Load(bytes, error) || package.files.empty()) {
            std::fprintf(stderr, "%s: package read failed: %s\n", argv[i], error.c_str());
            return 1;
        }
        if (info.content_type == xex::kInstallerContent && !package.Find("default.xexp")) {
            std::fprintf(stderr, "%s: no default.xexp\n", argv[i]);
            return 1;
        }
        std::printf("%s: title %08X type %08X; %zu files\n", info.display_name.c_str(),
                    info.title_id, info.content_type, package.files.size());
        for (const auto& file : package.files)
            std::printf("  %s: %zu bytes\n", file.name.c_str(), file.data.size());
    }
    return 0;
}
