#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace crackdown {

inline uint32_t ShaderWord(std::span<const uint8_t> bytes, size_t at) {
    return uint32_t(bytes[at]) << 24 | uint32_t(bytes[at + 1]) << 16 |
           uint32_t(bytes[at + 2]) << 8 | uint32_t(bytes[at + 3]);
}

// The SPK and RTW banks include the entry table in the virtual size. The
// vertex-only BSH bank reports table bytes separately. Each entry references
// a shader object in the virtual pool and its own allocation in the physical pool.
template <class Visit>
size_t VisitShaderBank(std::span<const uint8_t> bytes, const Visit& visit) {
    if (bytes.size() < 16) return 0;
    const size_t remaining = bytes.size() - 16;
    const size_t vertices = ShaderWord(bytes, 0), second = ShaderWord(bytes, 4);
    const size_t virtual_size = ShaderWord(bytes, 8), physical_size = ShaderWord(bytes, 12);
    if (physical_size > remaining || virtual_size > remaining - physical_size) return 0;
    const size_t separate_table = remaining - physical_size - virtual_size;
    const bool bounds_bank = separate_table != 0;
    if (bounds_bank && (separate_table != second || second != uint64_t(vertices) * 12)) return 0;
    const uint64_t count = uint64_t(vertices) + (bounds_bank ? 0 : second);
    if (!count || count > (remaining - physical_size) / 12) return 0;
    const size_t object_base = 16 + size_t(count) * 12;
    const size_t physical_base = bytes.size() - physical_size;
    const size_t object_size = physical_base - object_base;
    std::vector<uint32_t> code;
    size_t visited = 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t entry = 16 + i * 12;
        const size_t object = ShaderWord(bytes, entry + 4), physical = ShaderWord(bytes, entry + 8);
        const size_t object_end = i + 1 < count ? ShaderWord(bytes, entry + 16) : object_size;
        const size_t physical_end = i + 1 < count ? ShaderWord(bytes, entry + 20) : physical_size;
        const bool vertex = i < vertices;
        const size_t prefix = vertex ? 0x368 : 0x28;
        if ((object | physical) % 4 || object_end > object_size || physical_end > physical_size ||
            object > object_end || physical >= physical_end || object_end - object < prefix + 0x24) continue;
        const size_t at = object_base + object + prefix;
        const uint32_t tag = bounds_bank ? 0x102A1141u : (vertex ? 0x102A1101u : 0x102A1100u);
        if (ShaderWord(bytes, at) != tag) continue;
        const size_t header = ShaderWord(bytes, at + 4), block = ShaderWord(bytes, at + 8);
        const size_t info = ShaderWord(bytes, at + 0x18);
        if (header < 0x24 || header % 4 || header > object_end - object - prefix ||
            block > physical_end - physical || block > 0x100000 ||
            info < 0x24 || info % 4 || info > header - 8) continue;
        const size_t offset = ShaderWord(bytes, at + info), size = ShaderWord(bytes, at + info + 4);
        if (offset % 4 || !size || size % 12 || offset > block || size > block - offset) continue;
        const size_t start = physical_base + physical + offset;
        code.resize(size / 4);
        for (size_t j = 0; j < code.size(); ++j) code[j] = ShaderWord(bytes, start + 4 * j);
        visit(vertex, code.data(), code.size());
        ++visited;
    }
    return visited;
}

// Standalone XDK 4802 containers in the static image have adjacent virtual and physical blocks.
template <class Visit>
size_t VisitShaderContainers(std::span<const uint8_t> bytes, const Visit& visit) {
    auto word = [&](size_t at) { return ShaderWord(bytes, at); };
    std::vector<uint32_t> code;
    size_t count = 0;
    for (size_t at = 0; bytes.size() - at >= 0x24; at += 4) {
        const uint32_t tag = word(at);
        if (tag != 0x102A1100 && tag != 0x102A1101 && tag != 0x102A1141) continue;
        const size_t header = word(at + 4), physical = word(at + 8), info = word(at + 0x18);
        if (header < 0x24 || header % 4 || header > bytes.size() - at ||
            physical > bytes.size() - at - header || physical > 0x100000 ||
            info < 0x24 || info % 4 || info > header - 8) continue;
        const size_t offset = word(at + info), size = word(at + info + 4);
        if (offset % 4 || !size || size % 12 || offset > physical || size > physical - offset) continue;
        code.resize(size / 4);
        const size_t start = at + header + offset;
        for (size_t i = 0; i < code.size(); ++i) code[i] = word(start + 4 * i);
        visit((tag & 1) != 0, code.data(), code.size());
        ++count;
        at += (header + physical - 4) & ~size_t(3);
    }
    return count;
}

}  // namespace crackdown
