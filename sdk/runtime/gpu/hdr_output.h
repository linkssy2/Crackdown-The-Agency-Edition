#pragma once

namespace gpu {
inline constexpr float kHdrPaperWhiteNits = 203.f;
inline constexpr float kHdrPeakNits = 400.f;

// The title supplies a gamma-corrected SDR image. Expand its brightest
// highlights after the game ramp, preserving black and linear RGB ratios.
inline constexpr const char* kHdrLinearHlsl = R"hdr(
float3 HdrSrgbToLinear(float3 inputColor) {
    float3 c = saturate(inputColor);
    return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
}
float3 DecodeHdrUi(float3 srgb) {
    return 203.0 * HdrSrgbToLinear(srgb);
}
float3 DecodeHdrLinear(float3 srgb) {
    float3 rgb = HdrSrgbToLinear(srgb);
    float y = dot(rgb, float3(0.2126, 0.7152, 0.0722));
    float shoulder = saturate((y - 0.60) / 0.40);
    return rgb * (203.0 + (400.0 - 203.0) * shoulder * shoulder);
}
// Convert linear BT.709 to BT.2020 before applying ST 2084 in absolute nits.
float3 EncodeHdr10(float3 srgb) {
    const float3x3 to2020 = float3x3(
        0.627404, 0.329283, 0.043313,
        0.069097, 0.919540, 0.011363,
        0.016391, 0.088013, 0.895596);
    float3 nits = mul(to2020, DecodeHdrLinear(srgb));
    float3 p = pow(saturate(nits * 0.0001), 2610.0 / 16384.0);
    return pow((3424.0 / 4096.0 + p * (2413.0 / 128.0)) /
               (1.0 + p * (2392.0 / 128.0)), 2523.0 / 32.0);
}
)hdr";
inline constexpr const char* kHdr10Hlsl = kHdrLinearHlsl;
}  // namespace gpu
