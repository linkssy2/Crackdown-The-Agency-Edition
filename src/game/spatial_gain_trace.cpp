#include "cpu/ppc_context.h"
#include "../common/title_update.h"
#include "core/log.h"
#include "kernel/memory.h"

#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace spatial_gain_trace {

bool Enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("XEX_AUDIO_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return enabled && !crackdown::tu6;
}

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || !bytes || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}

uint32_t Word(const uint8_t* base, uint32_t address) {
    const uint8_t* p = base + address;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

template <size_t N>
void Words(unsigned event, const char* label, const std::array<uint32_t, N>& words) {
    std::array<char, N * 9 + 1> text{};
    for (size_t i = 0; i < N; ++i)
        std::snprintf(text.data() + i * 9, 10, "%08X%s", words[i], i + 1 == N ? "" : ",");
    LOGR("audio-gain-producer event=%u %s=%s", event, label, text.data());
}

template <size_t N>
std::array<uint32_t, N> Block(const uint8_t* base, uint32_t address) {
    std::array<uint32_t, N> words{};
    for (size_t i = 0; i < N; ++i) words[i] = Word(base, address + uint32_t(i * 4));
    return words;
}

// These hooks observe the original stfs operands, including negative finite
// gains. Test the float that stfs will store, so -0 stays a valid silent gain.
// No guest register, memory, arithmetic or effect state is changed.
void Trace(const PPCContext& ctx, const uint8_t* base, uint32_t site, unsigned gain_register, unsigned record_register) {
    const float stored = float(ctx.f[gain_register]);
    if ((std::isfinite(stored) && stored >= 0) || !Enabled()) return;
    static std::atomic<unsigned> count{0};
    if (count.load(std::memory_order_relaxed) >= 16) return;
    const unsigned event = count.fetch_add(1, std::memory_order_relaxed);
    if (event >= 16) return;

    const uint32_t sp = uint32_t(ctx.r[1]), owner = uint32_t(ctx.r[31]);
    const uint32_t reflector = uint32_t(ctx.r[30]), record = uint32_t(ctx.r[record_register]);
    const uint32_t parameters = uint32_t(ctx.r[25]);
    const bool stack_ok = base && !(sp & 15) && Readable(sp, 0x478);
    const bool owner_ok = base && Readable(owner, 0x280);
    const bool reflector_ok = base && Readable(reflector, 0x68);
    const bool parameters_ok = base && Readable(parameters, 0x30);
    LOGR("audio-gain-producer event=%u at=%08X owner=%08X reflector=%08X record=%08X sp=%08X "
         "gain=%08X gain64=%016llX parameters=%08X readable=%u,%u,%u,%u",
         event, site, owner, reflector, record, sp, std::bit_cast<uint32_t>(stored),
         static_cast<unsigned long long>(std::bit_cast<uint64_t>(ctx.f[gain_register])),
         parameters, unsigned(stack_ok), unsigned(owner_ok), unsigned(reflector_ok), unsigned(parameters_ok));
    Words(event, "f0,f9,f19,f27,f28,f29,f30,f31", std::array<uint32_t, 8>{
        std::bit_cast<uint32_t>(float(ctx.f[0])), std::bit_cast<uint32_t>(float(ctx.f[9])),
        std::bit_cast<uint32_t>(float(ctx.f[19])), std::bit_cast<uint32_t>(float(ctx.f[27])),
        std::bit_cast<uint32_t>(float(ctx.f[28])), std::bit_cast<uint32_t>(float(ctx.f[29])),
        std::bit_cast<uint32_t>(float(ctx.f[30])), std::bit_cast<uint32_t>(float(ctx.f[31]))});
    if (stack_ok) {
        // Native stores bind these offsets to the original calculations. The
        // azimuth slot D8 is not written on the guarded asin-skip branch; F8 and
        // 140 retain its normalized vertical component and absolute value.
        constexpr std::array<uint32_t, 17> offsets{
            0x140, 0xF8, 0xD0, 0xD8, 0x1B0, 0x150, 0x104, 0x10C, 0x1B8,
            0x170, 0x11C, 0x1C0, 0x114, 0x128, 0x190, 0x1B4, 0x130};
        std::array<uint32_t, offsets.size()> values{};
        for (size_t i = 0; i < offsets.size(); ++i) values[i] = Word(base, sp + offsets[i]);
        Words(event, "stack140,F8,D0,D8,1B0,150,104,10C,1B8,170,11C,1C0,114,128,190,1B4,130", values);
        Words(event, "source-copy", Block<4>(base, sp + 0x50));
        Words(event, "listener-copy", Block<4>(base, sp + 0x1D0));
        Words(event, "reflected-position", Block<3>(base, sp + 0x70));
        Words(event, "reflection-matrix", Block<16>(base, sp + 0x1E0));
        Words(event, "input-f1,f2,f3,f4,f5", std::array<uint32_t, 5>{
            Word(base, sp + 0x454), Word(base, sp + 0x45C), Word(base, sp + 0x464),
            Word(base, sp + 0x46C), Word(base, sp + 0x474)});
    }
    // Live object fields supplement the stack's captured operands. They may
    // have changed since the calculations; the log explicitly distinguishes them.
    if (owner_ok) Words(event, "owner-position-live", Block<4>(base, owner + 0x270));
    if (reflector_ok) {
        Words(event, "reflector-position-live", Block<4>(base, reflector));
        Words(event, "reflector-angle-height-id-live", Block<6>(base, reflector + 0x50));
    }
    if (parameters_ok) Words(event, "parameter-block-live", Block<12>(base, parameters));
    if (base && Readable(0x82BAE0DC, 0x14)) Words(event, "multipliers-live-82BAE0DC", Block<5>(base, 0x82BAE0DC));
    if (base && Readable(0x82E08EE0, 4)) Words(event, "asin-guard-live", Block<1>(base, 0x82E08EE0));
}
}  // namespace spatial_gain_trace

void TraceSpatialGainStore(PPCContext& ctx, uint8_t* base) {
    spatial_gain_trace::Trace(ctx, base, 0x82255B58, 9, 8);
}

void TraceSpatialGainMerge(PPCContext& ctx, uint8_t* base) {
    spatial_gain_trace::Trace(ctx, base, 0x82255C88, 0, 11);
}
