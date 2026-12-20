#include "xdk/hle.h"
#include "../common/title_update.h"

#include <array>
#include <atomic>
#include <mutex>
#ifdef _WIN32
#include <cstdlib>
#include <unordered_map>
#include "xdk/immediate_query.h"
#include "../common/local_lighting.h"
#endif

namespace {

#ifdef _WIN32
// Both light loops use r29+4360 for the query and ZPass/Total for visibility.
// The CPU-fence shortcut writes only ZPass=1, leaving the denominator untouched.
bool LightQuery(uint32_t query) {
    static const bool enabled = [] {
        using crackdown::ImageValue;
        const char* value = std::getenv("XEX_LIGHT_QUERIES");
        if (value && !std::strcmp(value, "0")) return false;
        const auto& image = kernel::LoadedImage();
        if (image.title_id != 0x4D5307DC || image.base != 0x82000000 || image.entry != ImageValue(0x82745DA8, 0x827CF278))
            return false;
        constexpr struct { uint32_t pc, word, updated_pc, updated_word; } checks[] = {
            {0x825BAEC4, 0x807D4360, 0x82626F3C, 0x807D4360},
            {0x825BAEC8, 0x48105E71, 0x82626F40, 0x48123191},
            {0x825BAED0, 0x409A008C, 0x82626F48, 0x409A008C},
            {0x825BAEF0, 0x814100EC, 0x82626F68, 0x814100EC},
            {0x825BAF28, 0xED806824, 0x82626FA0, 0xED806824},
            {0x825BAF80, 0x48105BB9, 0x82626FF8, 0x48122ED9},
            {0x825BAF94, 0x480FE24D, 0x8262700C, 0x4811B56D},
            {0x825BB34C, 0x91780030, 0x826273C4, 0x91780030},
            {0x825BB360, 0x807D4360, 0x826273D8, 0x807D4360},
            {0x825BB364, 0x481057D5, 0x826273DC, 0x48122AF5},
            {0x826C0D68, 0x89432A3D, 0x8274A100, 0x89432A3D},
            {0x826C0D78, 0x917F0000, 0x8274A110, 0x917F0000}
        };
        for (const auto& check : checks) {
            const auto pc = ImageValue(check.pc, check.updated_pc);
            if (!image.Contains(pc, 4) || kernel::R32(pc) != ImageValue(check.word, check.updated_word)) return false;
        }
        return true;
    }();
    if (!enabled || !query || kernel::R32(query + 4) != 9)
        return false;
    const uint32_t device = kernel::R32(query);
    return device && (kernel::R8(device + 0x2A3D) & 4);
}

std::mutex lights_lock;
std::unordered_map<uint32_t, uint32_t> measured_lights;

void MeasureLight(uint32_t query, uint32_t owner) {
    std::lock_guard lock(lights_lock);
    if (LightQuery(query) && d3d::MeasureImmediate(kernel::R32(query), query, crackdown::LocalLightQuad)) {
        measured_lights[query] = owner;
    } else {
        measured_lights.erase(query);
        static unsigned rejected = 0;
        if (diag::Enabled() && ++rejected <= 2) LOGR("light queries: native fallback for %08X", query);
    }
}

bool ReadLight(PPCContext& ctx, uint32_t query, uint32_t output) {
    std::lock_guard lock(lights_lock);
    const auto it = measured_lights.find(query);
    if (it == measured_lights.end()) return false;
    if (it->second != uint32_t(ctx.r[29]) || !LightQuery(query)) {
        measured_lights.erase(it);
        return false;
    }
    gpu::QueryCounts counts{};
    const auto status = d3d::PollImmediate(query, counts);
    if (status == gpu::QueryStatus::Pending) {
        // Both loops preserve the last visibility and skip reissue on S_FALSE.
        ctx.r[3] = 1;
        return true;
    }
    measured_lights.erase(it);
    if (status != gpu::QueryStatus::Ready) return false;
    kernel::W32(output, counts.zpass);
    kernel::W32(output + 4, counts.zfail);
    kernel::W32(output + 8, counts.stencil_fail);
    kernel::W32(output + 12, counts.total);
    ctx.r[3] = 0;
    if (!diag::Enabled()) return true;
    static unsigned reports[4]{};
    const unsigned kind = !counts.total ? 0 : !counts.zpass ? 1 : counts.zpass == counts.total ? 2 : 3;
    if (reports[kind] < 3) {
        ++reports[kind];
        LOGR("light queries: measured ZPass=%u Total=%u", counts.zpass, counts.total);
    }
    return true;
}
#endif

// Base-disc query ABI and register offsets.
void TraceIssue(uint32_t query, uint32_t flags, uint32_t caller) {
    static std::mutex mutex;
    static std::atomic<bool> complete{false};
    static uint32_t issues = 0, transitions = 0;
    static std::array<uint32_t, 8> previous{};
    if (complete.load(std::memory_order_relaxed) || !query) return;

    std::lock_guard lock(mutex);
    const uint32_t device = kernel::R32(query);
    const uint32_t type = kernel::R32(query + 4);
    if (!device) return;
    if (issues < 32) {
        LOGR("query4802: Issue #%u lr=%08X query=%08X type=%u flags=%08X dev=%08X gpuFlags=%02X",
             ++issues, caller, query, type, flags, device, unsigned(kernel::R8(device + 0x2A3D)));
    }
    if (type == 9 && transitions < 16) {
        const std::array<uint32_t, 8> state{
            device, flags, kernel::R32(query + 0x10), kernel::R32(device + 0x28B4),
            kernel::R32(device + 0x285C), kernel::R32(device + 0x2880),
            kernel::R32(device + 0x287C), kernel::R8(device + 0x2A3D)};
        if (!transitions || state != previous) {
            previous = state;
            LOGR("query4802: State #%u lr=%08X query=%08X dev=%08X issue=%08X queryState=%u "
                 "depth=%08X colorMask=%08X stencilFront=%08X stencilBack=%08X gpuFlags=%02X "
                 "fence=%08X tiles=%u verticesEnd=%08X",
                 ++transitions, caller, query, state[0], state[1], state[2], state[3], state[4],
                 state[5], state[6], state[7], kernel::R32(query + 0x14), kernel::R32(query + 0x90),
                 kernel::R32(device + 0x3314));
        }
    }
    complete.store(issues == 32 && transitions == 16, std::memory_order_relaxed);
}

void TraceResult(uint32_t query, uint32_t output, uint32_t size, uint32_t flags,
                 uint32_t caller, uint32_t result) {
    static std::atomic<uint32_t> count{0};
    if (result != 0 || size < 16 || !query || !output || count.load(std::memory_order_relaxed) >= 32)
        return;
    if (kernel::R32(query + 4) != 9) return;
    const uint32_t index = count.fetch_add(1, std::memory_order_relaxed);
    if (index >= 32) return;
    const uint32_t device = kernel::R32(query);
    LOGR("query4802: GetData #%u lr=%08X query=%08X out=%08X size=%u flags=%08X hr=%08X "
         "ZPass=%u ZFail=%u StencilFail=%u Total=%u gpuFlags=%02X queryState=%u fence=%08X tiles=%u",
         index + 1, caller, query, output, size, flags, result,
         kernel::R32(output), kernel::R32(output + 4), kernel::R32(output + 8), kernel::R32(output + 12),
         device ? unsigned(kernel::R8(device + 0x2A3D)) : 0, kernel::R32(query + 0x10),
         kernel::R32(query + 0x14), kernel::R32(query + 0x90));
}

}  // namespace

PPC_EXTERN_FUNC(__imp__sub_826C0B38);
PPC_EXTERN_FUNC(__imp__sub_826C0D38);

PPC_FUNC(sub_826C0B38) {
    if (!crackdown::tu6 && diag::Enabled()) TraceIssue(uint32_t(ctx.r[3]), uint32_t(ctx.r[4]), uint32_t(ctx.lr));
#ifdef _WIN32
    if (uint32_t(ctx.lr) == crackdown::ImageValue(0x825BB368, 0x826273E0) && uint32_t(ctx.r[4]) == 1)
        MeasureLight(uint32_t(ctx.r[3]), uint32_t(ctx.r[29]));
#endif
    __imp__sub_826C0B38(ctx, base);
}

PPC_FUNC(sub_826C0D38) {
    const uint32_t query = uint32_t(ctx.r[3]), output = uint32_t(ctx.r[4]);
    const uint32_t size = uint32_t(ctx.r[5]), flags = uint32_t(ctx.r[6]), caller = uint32_t(ctx.lr);
#ifdef _WIN32
    const bool light = caller == crackdown::ImageValue(0x825BAECC, 0x82626F44) && size == 16 && !flags && output;
    if (light && ReadLight(ctx, query, output)) return;
#endif
    __imp__sub_826C0D38(ctx, base);
#ifdef _WIN32
    // This caller reuses its four-word stack buffer for every light. On the one-word CPU
    // shortcut use the game's zero-denominator branch, never another light's previous Total.
    if (light && !uint32_t(ctx.r[3]) && LightQuery(query)) kernel::W32(output + 12, 0);
#endif
    if (!crackdown::tu6 && diag::Enabled()) TraceResult(query, output, size, flags, caller, uint32_t(ctx.r[3]));
}
