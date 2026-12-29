#pragma once

#include "gpu/hdr_output.h"

#include <dxgi1_6.h>
#include <wrl/client.h>

#include <atomic>
#include <string>

namespace gpu::dxgi_hdr {

inline constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
inline std::atomic<unsigned> display_generation{0};

// The game has already applied its display ramp. ImGui draws straight-alpha
// into transparent BGRA8, leaving premultiplied sRGB in the second texture.
inline const std::string& Shader() {
    static const std::string source = std::string(kHdrLinearHlsl) + R"(
Texture2D<float4> gameLayer : register(t0);
Texture2D<float4> uiLayer : register(t1);
float4 vs(uint id : SV_VertexID) : SV_Position {
    return float4((id & 1) * 4.0 - 1.0, 1.0 - (id >> 1) * 4.0, 0, 1);
}
float4 composite(float4 position : SV_Position) : SV_Target {
    int3 pixel = int3(position.xy, 0);
    float3 nits = DecodeHdrLinear(gameLayer.Load(pixel).rgb);
    float4 ui = uiLayer.Load(pixel);
    if (ui.a > 0) nits = lerp(nits, DecodeHdrUi(ui.rgb / max(ui.a, 1.0 / 255.0)), ui.a);
    return float4(nits / 80.0, 1);
}
)";
    return source;
}

// scRGB presentation support alone also succeeds on many SDR desktops.
inline bool DisplayActive(IDXGISwapChain1* swap) {
    Microsoft::WRL::ComPtr<IDXGIOutput> output;
    Microsoft::WRL::ComPtr<IDXGIOutput6> output6;
    DXGI_OUTPUT_DESC1 desc{};
    return SUCCEEDED(swap->GetContainingOutput(&output)) && SUCCEEDED(output.As(&output6)) &&
           SUCCEEDED(output6->GetDesc1(&desc)) && desc.AttachedToDesktop &&
           desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
}

inline bool SetSpace(IDXGISwapChain1* swap, DXGI_COLOR_SPACE_TYPE space) {
    Microsoft::WRL::ComPtr<IDXGISwapChain3> chain;
    UINT flags = 0;
    return SUCCEEDED(swap->QueryInterface(IID_PPV_ARGS(&chain))) &&
           SUCCEEDED(chain->CheckColorSpaceSupport(space, &flags)) &&
           (flags & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT) &&
           SUCCEEDED(chain->SetColorSpace1(space));
}

struct Output {
    bool requested = false;
    bool active = false;
    HMONITOR monitor = nullptr;
    unsigned generation = 0;

    bool Changed(HWND window) const {
        if (!requested) return active;
        return generation != display_generation.load(std::memory_order_relaxed) ||
               monitor != MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    }

    // Start with a valid SDR chain so the actual containing display is known.
    // No references to the old back buffers may survive either ResizeBuffers.
    template<class Prepare, class Acquire, class Release>
    bool Configure(IDXGISwapChain1* swap, HWND window, UINT w, UINT h, UINT flags, bool initial,
                   DXGI_FORMAT sdr, Prepare prepare, Acquire acquire, Release release) {
        const bool was_hdr = active;
        active = false;
        bool switched = false;
        if (was_hdr) release();
        if (requested) {
            generation = display_generation.load(std::memory_order_relaxed);
            monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
            if (DisplayActive(swap) && prepare() && SUCCEEDED(swap->ResizeBuffers(0, w, h, kFormat, flags))) {
                switched = SetSpace(swap, DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
                if (switched && acquire()) {
                    active = true;
                    return true;
                }
                initial = false;
            }
            release();
        }
        if (!initial && FAILED(swap->ResizeBuffers(0, w, h, sdr, flags))) return false;
        if ((was_hdr || switched) && !SetSpace(swap, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709)) return false;
        return acquire();
    }
};

}  // namespace gpu::dxgi_hdr
