#include "../../third_party/rexliveless/src/guest.h"
#include "../../third_party/rexliveless/src/live_storage.h"
#include "core/log.h"
#include <cstdio>
#include <string>

namespace {
using namespace rexglue_guide::guest;
constexpr uint32_t kCapacity = 0xD7D4;

// 827186DC..82718738 reads a BE header followed by nine-byte records.
// Reject truncation before the title can mistake zero padding for a valid list.
bool ValidFile(const uint8_t* bytes, size_t size, uint32_t index) {
    if (!bytes || size < 12 || size > kCapacity || Load32(bytes) != 0xFEED0001 ||
        Load32(bytes + 4) != index) return false;
    const uint32_t count = Load32(bytes + 8);
    return count <= 5000 && size >= 12 + 9 * count;
}
}  // namespace

// The XDK routine otherwise marshals this into an unsupported FC/50009 task.
// Only accept the exact per-title path the signed-in Guide constructed.
bool DownloadCrackdownTitleFile(PPCContext& ctx, uint8_t* base) {
    using namespace rexglue_guide;
    const uint32_t user = ctx.r[3], path = ctx.r[4], buffer = ctx.r[6], results = ctx.r[8];
    const uint32_t ov = ctx.r[9], worker = ctx.r[31];
    if (!base || base != kernel::g_base || RunningTitleId() != 0x4D5307DC || user >= 4 ||
        ctx.r[5] != kCapacity || ctx.r[7] != 20 || !ValidRange(worker, 112) ||
        ov != worker + 60 || results != worker + 92 || Load32(base + worker) != user ||
        Load32(base + worker + 48) != 2 || Load32(base + worker + 88) != buffer ||
        !ValidRange(buffer, kCapacity) || Load32(base + ov)) return false;
    const uint32_t index = Load32(base + worker + 56);
    if (index >= 32) return false;
    char name[48];
    const int length = std::snprintf(name, sizeof(name), "rxl/2/4D5307DC/-/-/banner%02u", index);
    if (length <= 0 || size_t(length) >= sizeof(name) || !ValidRange(path, (length + 1) * 2)) return false;
    for (int i = 0; i <= length; ++i)
        if (Load16(base + path + 2 * i) != name[i]) return false;

    // The worker polls ov and reads the byte count even on failure. It reuses
    // the same results buffer across files. Never expose an earlier success.
    Fill(base + results, 0, 20);
    StartOverlapped(ov);
    auto finish = [=](uint32_t error, const uint8_t* bytes, size_t size) {
        if (!error && !ValidFile(bytes, size, index)) error = 0x8007000D;
        if (Stopping() || !ValidRange(worker, 112) || !ValidRange(buffer, kCapacity) ||
            Load32(base + worker + 88) != buffer || Load32(base + worker + 56) != index ||
            Load32(base + ov) != 997) return;
        if (!error) {
            Copy(base + buffer, bytes, size);
            Store32(base + results, uint32_t(size));
        }
        LOGR("Crackdown title storage: status=%08X bytes=%u", error, error ? 0u : uint32_t(size));
        CompleteOverlapped(ov, error ? 1627 : 0, error, error ? 0u : uint32_t(size));
    };
    try {
        if (!storage::StartTitleDownload(user, name, ov, finish)) finish(0x80004005, nullptr, 0);
    } catch (const std::exception&) {
        finish(0x80004005, nullptr, 0);
    }
    ctx.r[3] = 997;
    return true;
}

// 827183C4 frees the data immediately. Wait out any completion already
// publishing to this worker, and detach all outstanding network work first.
bool CancelCrackdownTitleFile(PPCContext& ctx, uint8_t* base) {
    const uint32_t ov = ctx.r[3];
    if (base != kernel::g_base || !ValidRange(ov, 28) ||
        !rexglue_guide::storage::CancelTitleDownload(ov)) return false;
    if (Load32(base + ov) == 997) CompleteOverlapped(ov, 995, 0x800703E3, 0);
    ctx.r[3] = 0;
    return true;
}
