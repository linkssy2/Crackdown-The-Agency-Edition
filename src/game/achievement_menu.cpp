// Native Agency Info. The title reads local unlocks through a different API
// from the Guide. Both surfaces must see the same snapshot of the player's SPA.
#include "achievement_menu.h"
#include "xam/xam.h"
#include "../../third_party/rexliveless/src/enumerator.h"
#include "../../third_party/rexliveless/src/image.h"
#include "../../third_party/rexliveless/src/keyboard.h"
#include "../../third_party/rexliveless/src/live.h"

namespace crackdown {
namespace {
using namespace rexglue_guide;
constexpr uint32_t kTitle = 0x4D5307DC, kRow = 36;
kernel::ExportFn original_list, original_tile;

// 8244031C scans by ID until zero, even with a valid XOVERLAPPED count.
// Keep the terminator before the UTF-16 pool. The caller owns all pointers.
class MenuRows final : public enumerator::Enumerator {
public:
    MenuRows(uint32_t size, std::vector<xam::Achievement> list)
        : Enumerator(1, size), rows(std::move(list)) {}

    uint32_t WriteItems(uint32_t address, uint8_t* buffer, uint32_t* count) override {
        if (rows.empty()) return enumerator::kNoMoreFiles;
        uint32_t tail = uint32_t(rows.size() + 1) * kRow;
        uint8_t* row = buffer;
        auto text = [&](const std::string& s) {
            const auto offset = tail;
            const auto value = Utf8ToUtf16(s);
            if (tail + 2 * (value.size() + 1) > item_size()) throw guest::InsufficientBuffer();
            for (char16_t c : value) {
                ppc_st16(buffer + tail, c);
                tail += 2;
            }
            tail += 2; // XamEnumerate clears the checked buffer, including terminators.
            return address + offset;
        };
        for (const auto& a : rows) {
            // 824451F4..82445354 reads id, strings, score, FILETIME and flags.
            ppc_st32(row, a.id);
            ppc_st32(row + 4, text(a.name));
            ppc_st32(row + 8, text(a.description));
            ppc_st32(row + 12, text(a.locked_description));
            ppc_st32(row + 16, a.image);
            ppc_st32(row + 20, a.gamerscore);
            const uint64_t time = a.unlocked ? (a.unlocked + 11644473600ull) * 10000000ull : 0;
            ppc_st32(row + 24, uint32_t(time));
            ppc_st32(row + 28, uint32_t(time >> 32));
            // All 43 base XACH rows carry 0x09. Mark local unlocks only.
            ppc_st32(row + 32, 0x09 | (a.unlocked ? 0x20000 : 0));
            row += kRow;
        }
        *count = uint32_t(rows.size());
        rows.clear();
        return 0;
    }

private:
    std::vector<xam::Achievement> rows;
};

bool OwnProfile(uint64_t xuid) {
    if (!xuid || xuid == xam::kOfflineXuid) return true;
    const auto s = live::Snapshot();
    return s.signed_in && s.me.xuid == xuid;
}

void CreateList(PPCContext& ctx, uint8_t* base) {
    const kernel::Args a{ctx};
    // The disc makes one all-fields request at 82440598. Keep the SDK's
    // behavior for other titles, remote players and other query shapes.
    if (base != kernel::g_base || guest::RunningTitleId() != kTitle || a[0] || a[1] ||
        a[3] != UINT32_MAX || a[4] || a[5] != 1024 || !OwnProfile(a.Wide(2))) {
        if (original_list) return original_list(ctx, base);
        return guest::Return(ctx, xam::kErrorNotFound);
    }
    if (!guest::ValidRange(a[6], 4) || !guest::ValidRange(a[7], 4))
        return guest::Return(ctx, xam::kErrorInvalidParameter);
    auto list = xam::Achievements();
    // Each UTF-8 byte contributes at most one UTF-16 code unit.
    size_t size = (list.size() + 1) * kRow;
    for (const auto& row : list)
        size += 2 * (row.name.size() + row.description.size() + row.locked_description.size() + 3);
    if (list.empty() || list.size() > a[5] || size > 1024 * 1024)
        return guest::Return(ctx, xam::kErrorFunctionFailed);
    auto rows = std::make_unique<MenuRows>(uint32_t(size), std::move(list));
    const auto handle = enumerator::Create(std::move(rows), 0, 0xFB, 0, 0, a[3]);
    if (!handle) return guest::Return(ctx, xam::kErrorFunctionFailed);
    kernel::W32(a[6], uint32_t(size));
    kernel::W32(a[7], handle);
    guest::Return(ctx, 0);
}

void ReadTile(PPCContext& ctx, uint8_t* base) {
    // 824408C4 -> 827449A0 -> 82744938 requests type 0, 64x64 ARGB.
    const kernel::Args a{ctx};
    if (base != kernel::g_base || guest::RunningTitleId() != kTitle || a[0] || a[1] || a[3]) {
        if (original_tile) return original_tile(ctx, base);
        return guest::Return(ctx, xam::kErrorNotFound);
    }
    if (a[5] != 256 || a[6] != 64 || !guest::ValidRange(a[4], 64 * 256) ||
        (a[7] && !guest::ValidRange(a[7], 28)))
        return guest::Return(ctx, xam::kErrorInvalidParameter);
    const auto png = xam::AchievementImage(a[2]);
    int width = 0, height = 0;
    const auto rgba = png.empty() ? std::vector<uint8_t>{} : image::Decode(png.data(), png.size(), &width, &height);
    if (width != 64 || height != 64 || rgba.size() != 64 * 256)
        return guest::Return(ctx, xam::Complete(a[7], xam::kErrorNotFound));
    auto* dst = base + a[4];
    for (size_t i = 0; i < rgba.size(); i += 4) {
        dst[i] = rgba[i + 3];
        dst[i + 1] = rgba[i];
        dst[i + 2] = rgba[i + 1];
        dst[i + 3] = rgba[i + 2];
    }
    guest::Return(ctx, xam::Complete(a[7], 0));
}
} // namespace

void InitializeAchievementMenu() {
    using namespace kernel;
    if (FindExport(Library::Xam, 0x2EE) == CreateList) return;
    original_list = FindExport(Library::Xam, 0x2EE);
    original_tile = FindExport(Library::Xam, 0x2F5);
    RegisterExport(Library::Xam, 0x2EE, CreateList);
    RegisterExport(Library::Xam, 0x2F5, ReadTile);
}
} // namespace crackdown
