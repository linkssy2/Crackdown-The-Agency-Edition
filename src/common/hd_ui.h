#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include "hd_map.h"

namespace crackdown {
// DXIL pairs seen on the final 1280x720 interface passes. Some pixel programs
// also draw world geometry, so never select a shader by its pixel key alone.
inline bool UiPair(uint64_t vs, uint64_t ps) {
    switch (ps) {
    case 0x001dd210cf68ea11: return vs == 0x5f8de8fee2274b09 || vs == 0xaf31c599a5be6457; // XUI
    case 0x2143c2ecfd132508: return vs == 0xfd1c9271ceae60a2 || vs == 0x66472f9425f5ffcf; // font and prompts
    case 0x9a3c5e0a2254e39e: return vs == 0xa4c3970caa2a3766 || vs == 0xc4f984759f369926; // rotating map
    case 0xdd1858e658cdbd7a: return vs == 0x13a1ed1bb315b686 || vs == 0x6cef55faf3de4a38; // two-layer HUD masks
    case 0x61eb6e1ec52fc951: return vs == 0x3b19468437f0c565 || vs == 0x703a8078999e67dd;
    case 0xfa1b0d45ad316716: return vs == 0x9ec0070236c7e4a6 || vs == 0x949fc17fe15fe871;
    case 0xe2229e8ef3df0ff5: return vs == 0x3b19468437f0c565;
    default: return false;
    }
}

// Reconstruct coverage in source texels at each output pixel. Retain the
// original fetch for minification. The rotating map has its own filter.
// Combine the positive cubic weights into one bilinear tap per axis, omit
// the four small corner weights and normalize. Clamp channels independently
// so font masks stay separate and narrow outlines don't ring outside edges.
inline bool ReconstructUi(uint64_t ps, std::string& hlsl) {
    if (ps == 0x9a3c5e0a2254e39e) return ReconstructHdMap(hlsl);
    constexpr std::string_view sample = "float4 ft = t0.Sample(g_samplers[g_ps_samplers[0].x], uv);";
    constexpr std::string_view second = "float4 ft = t1.Sample(g_samplers[g_ps_samplers[0].y], uv);";
    const auto first = hlsl.find(sample);
    if (first == std::string::npos || hlsl.find(sample, first + 1) != std::string::npos ||
        hlsl.find("float2 size; t0.GetDimensions(size.x, size.y);") == std::string::npos ||
        hlsl.find("ReconstructUi(") != std::string::npos) return false;
    hlsl.insert(first + sample.size(), "\n            ft = ReconstructUi(t0, g_samplers[g_ps_samplers[0].x], uv, size, ft);");
    const auto next = hlsl.find(second);
    if (next != std::string::npos)
        hlsl.insert(next + second.size(), "\n            ft = ReconstructUi(t1, g_samplers[g_ps_samplers[0].y], uv, size, ft);");
    hlsl.insert(0, R"(
float4 ReconstructUi(Texture2D<float4> image, SamplerState smp, float2 uv, float2 size, float4 original) {
    float2 p = uv * size;
    float2 dx = ddx(p), dy = ddy(p);
    float footprint = max(dot(dx, dx), dot(dy, dy));
    if (footprint >= 1.0) return original;
    float2 a = floor(p - 0.5) + 0.5;
    float2 f = p - a;
    float2 w0 = -0.5 * f * (1 - f) * (1 - f);
    float2 w3 = -0.5 * f * f * (1 - f);
    float2 w12 = 1 - w0 - w3;
    float2 w2 = f * (0.5 + f * (2 - 1.5 * f));
    float2 mid = (a + w2 / w12) / size;
    float2 lo = (a - 1) / size;
    float2 hi = (a + 2) / size;
    float4 center = image.SampleLevel(smp, mid, 0);
    float4 left = image.SampleLevel(smp, float2(lo.x, mid.y), 0);
    float4 right = image.SampleLevel(smp, float2(hi.x, mid.y), 0);
    float4 top = image.SampleLevel(smp, float2(mid.x, lo.y), 0);
    float4 bottom = image.SampleLevel(smp, float2(mid.x, hi.y), 0);
    float4 color = center * (w12.x * w12.y)
                 + (left * w0.x + right * w3.x) * w12.y
                 + (top * w0.y + bottom * w3.y) * w12.x;
    color /= 1 - (w0.x + w3.x) * (w0.y + w3.y);
    float4 low = min(center, min(min(left, right), min(top, bottom)));
    float4 high = max(center, max(max(left, right), max(top, bottom)));
    return lerp(original, clamp(color, low, high), 1 - smoothstep(0.25, 1, footprint));
}
)");
    return true;
}
}
