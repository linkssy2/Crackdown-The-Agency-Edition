#include "../common/title_update.h"
#include "../common/pc_prompts.h"
#include "population_traffic.h"
#include "kernel/kernel.h"

namespace {
bool PromptParserActive() {
    static const bool verified = [] {
        const auto& image = kernel::LoadedImage();
        return image.title_id == 0x4D5307DC && image.base == 0x82000000 && image.entry == crackdown::ImageValue(0x82745DA8, 0x827CF278) &&
            image.Contains(crackdown::ImageValue(0x823D5408, 0x8241D020), 0x1C0) && kernel::R32(crackdown::ImageValue(0x823D5418, 0x8241D030)) == 0x7CBA2B78 &&
            kernel::R32(crackdown::ImageValue(0x823D542C, 0x8241D044)) == 0x817A0014 && kernel::R32(crackdown::ImageValue(0x823D5508, 0x8241D120)) == 0x815B0018 &&
            kernel::R32(crackdown::ImageValue(0x823D5510, 0x8241D128)) == 0xA0CB0000;
    }();
    return verified && crackdown::pc_prompts.load(std::memory_order_relaxed) && input::KeyboardPort() >= 0;
}

bool PromptRange(uint32_t address, uint32_t bytes) {
    if (!address || (address & 1) || address > UINT32_MAX - bytes) return false;
    for (uint64_t page = address & ~uint64_t(mem::kPage-1); page < address+bytes; page += mem::kPage)
        if (!mem::IsCommitted(uint32_t(page))) return false;
    return true;
}

// Supply a read-only temporary source to the game's tag expander. Its output
// and any heap allocations remain entirely owned by the original UI code.
bool PreparePrompt(PPCContext& ctx, uint8_t* base) {
    const uint32_t src = uint32_t(ctx.r[5]), sp = uint32_t(ctx.r[1]);
    if (!base || (src & 3) || !PromptRange(src, 28)) return false;
    const uint32_t length = ppc_ld32(base+src+20), capacity = ppc_ld32(base+src+24);
    if (length < 3 || length > 2048 || length > capacity) return false;
    const uint32_t chars = capacity < 8 ? src+4 : ppc_ld32(base+src+4);
    if (!PromptRange(chars, 2*length)) return false;
    uint32_t first = 0;
    while (first < length && ppc_ld16(base+chars+2*first) != '<') ++first;
    if (first == length && (length < 15 || ppc_ld16(base+chars) != 'P' ||
                            ppc_ld16(base+chars+12) != 'S')) return false;
    std::u16string source(length, 0);
    for (uint32_t i = 0; i < length; ++i) source[i] = char16_t(ppc_ld16(base+chars+2*i));
    const auto text = crackdown::PcPromptText(source, crackdown::GetInputPreferences());
    if (text.empty() || text.size() > 2048) return false;

    // Keep the ABI linkage/argument area clear, align the frame, and leave
    // space for the parser and its callees above the guest's guard page.
    const auto size = uint32_t(text.size());
    const uint32_t frame = (128 + 2*(size+1) + 15) & ~15u;
    if (sp < mem::kStackBase + frame + mem::kPage || sp > mem::kStackEnd || (sp & 15) ||
        !PromptRange(sp-frame-mem::kPage, frame+mem::kPage)) return false;
    const uint32_t stack = sp-frame, temp = stack+96, data = size < 8 ? temp+4 : temp+32;
    ppc_st32(base+stack, sp);
    ppc_st32(base+temp, 0);
    if (size >= 8) ppc_st32(base+temp+4, data);
    ppc_st32(base+temp+20, size);
    ppc_st32(base+temp+24, size < 8 ? 7 : size);
    for (uint32_t i = 0; i <= size; ++i) ppc_st16(base+data+2*i, text[i]);
    ctx.r[1] = stack;
    ctx.r[5] = temp;
    static std::atomic_flag reported{};
    if (!reported.test(std::memory_order_relaxed) && !reported.test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown PC key prompts: native button markup replaced");
    return true;
}
}

// The host's loaded() callback runs before game: is mounted. At entry the
// original assets are readable and the guest hasn't opened them yet.
PPC_EXTERN_FUNC(__imp__sub_82745DA8);
PPC_FUNC(sub_82745DA8) {
    crackdown::InitializePromptIcons();
    crackdown::traffic::InitializeTrafficAssets();
    __imp__sub_82745DA8(ctx, base);
}

PPC_EXTERN_FUNC(__imp__sub_823D5408);
PPC_FUNC(sub_823D5408) {
    const auto sp = ctx.r[1], source = ctx.r[5];
    const bool replaced = PromptParserActive() && PreparePrompt(ctx, base);
    __imp__sub_823D5408(ctx, base);
    if (replaced) {
        ctx.r[1] = sp;
        ctx.r[5] = source;
    }
}
