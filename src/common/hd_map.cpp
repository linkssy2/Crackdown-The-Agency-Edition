#include "hd_map.h"

#include <string_view>

namespace crackdown {
bool ReconstructHdMap(std::string& hlsl) {
    const std::string smp = hlsl.find("SamplerState s0 : register(") != std::string::npos ?
        "s0" : "g_samplers[g_ps_samplers[0].x]";
    const auto sample = "float4 ft = t0.Sample(" + smp + ", uv);";
    const auto first = hlsl.find(sample);
    if (first == std::string::npos || hlsl.find(sample, first + 1) != std::string::npos ||
        (hlsl.find("Texture2D<float4> t0 : register(t0);") == std::string::npos &&
         hlsl.find("Texture2D<float4> t0 : register(t0, space2);") == std::string::npos) ||
        hlsl.find("r[0].y = ft.w;") == std::string::npos || hlsl.find("r[0].xzwy") == std::string::npos ||
        hlsl.find("BoolConst(128)") == std::string::npos || hlsl.find("HdMap(") != std::string::npos ||
        hlsl.find("ReconstructUi(") != std::string::npos) return false;
    hlsl.insert(first + sample.size(), "\n                ft = HdMap(t0, " + smp + ", uv, ft);");
    hlsl.insert(0, R"(
float MapDifference(float3 a, float3 b) {
    float3 d = abs(a - b);
    return max(d.x, max(d.y, d.z));
}

// map_world keeps the guest UVs when the one-level BC7 replacement is bound.
// Address the actual SRV, including the last texel in each direction.
float3 MapTexel(Texture2D<float4> image, int2 p, int last) {
    return image.Load(int3(clamp(p, 0, last), 0)).rgb;
}

float4 HdMap(Texture2D<float4> image, SamplerState smp, float2 uv, float4 original) {
    uint width, height, levels;
    image.GetDimensions(0, width, height, levels);
    float2 dx = ddx(uv), dy = ddy(uv);
    if ((width != 2048 && width != 4096) || height != width || levels != 1) return original;
    float footprint = max(dot(dx, dx), dot(dy, dy)) * float(width * width);
    [branch] if (footprint >= 1) {
        // With no smaller mip, integrate the rotated pixel footprint. Fade in
        // from the native 1:1 sample and leave the title's alpha untouched.
        float2 u = 0.25 * (dx + dy), v = 0.25 * (dx - dy);
        float3 area = image.SampleLevel(smp, uv + u, 0).rgb + image.SampleLevel(smp, uv - u, 0).rgb
                    + image.SampleLevel(smp, uv + v, 0).rgb + image.SampleLevel(smp, uv - v, 0).rgb;
        return float4(lerp(original.rgb, area * 0.25, smoothstep(1, 4, footprint)), original.a);
    }

    int last = int(width) - 1;
    float2 p = uv * float(width) - 0.5;
    int2 i = int2(floor(p));
    float2 f = frac(p);
    float3 a = MapTexel(image, i, last),                 b = MapTexel(image, i + int2(1, 0), last);
    float3 c = MapTexel(image, i + int2(0, 1), last),    d = MapTexel(image, i + int2(1, 1), last);
    float3 n0 = MapTexel(image, i + int2(0, -1), last), n1 = MapTexel(image, i + int2(1, -1), last);
    float3 s0 = MapTexel(image, i + int2(0, 2), last),  s1 = MapTexel(image, i + int2(1, 2), last);
    float3 w0 = MapTexel(image, i + int2(-1, 0), last), w1 = MapTexel(image, i + int2(-1, 1), last);
    float3 e0 = MapTexel(image, i + int2(2, 0), last),  e1 = MapTexel(image, i + int2(2, 1), last);

    // Keep weak compression seams linear. Steepen strong steps symmetrically
    // around the original half-texel edges, retaining one-texel streets.
    float2 edge = float2(lerp(MapDifference(a,b), MapDifference(c,d), f.y),
                         lerp(MapDifference(a,c), MapDifference(b,d), f.x));
    // Neighboring blocks often differ by a 5-bit endpoint step (~8/255).
    float2 threshold = float2((i.x & 3) == 3 ? 9 : 2, (i.y & 3) == 3 ? 9 : 2);
    float2 strength = smoothstep(threshold, threshold + 14, edge * 255);
    f = lerp(f, f * f * (3 - 2 * f), strength);

    // Compare the two diagonals and their parallel continuations. A tie is
    // bilinear. Transfer at most the two smaller opposing weights, so every
    // result is a convex combination of the original four colors.
    float ad = 2 * MapDifference(a,d) + MapDifference(n0,b) + MapDifference(w0,c)
             + MapDifference(b,e1) + MapDifference(c,s1);
    float bc = 2 * MapDifference(b,c) + MapDifference(n1,a) + MapDifference(e0,d)
             + MapDifference(a,w1) + MapDifference(d,s0);
    float direction = (bc - ad) / max(ad + bc, 0.001);
    float transfer = direction > 0 ? min(f.x * (1 - f.y), f.y * (1 - f.x))
                                   : min((1 - f.x) * (1 - f.y), f.x * f.y);
    float3 color = lerp(lerp(a,b,f.x), lerp(c,d,f.x), f.y);
    color += (a + d - b - c) * (direction * transfer * min(strength.x, strength.y));
    return float4(lerp(original.rgb, color, 1 - smoothstep(0.25, 1, footprint)), original.a);
}
)");
    return true;
}
}
