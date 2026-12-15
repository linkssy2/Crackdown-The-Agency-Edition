#pragma once
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace crackdown {
class FrameOverlay {
    // Store real frame intervals. Renderer FPS is averaged over a longer window.
    static constexpr size_t kSamples = 180;
    std::array<float, kSamples> times{};
    size_t head = 0, count = 0;

public:
    void Draw(bool enabled, double fps, ImFont* font = nullptr, uint32_t cap = 60) {
        if (!enabled) {
            head = count = 0;
            return;
        }
        const auto& io = ImGui::GetIO();
        const float ms = io.DeltaTime * 1000.f;
        if (std::isfinite(ms) && ms > 0) {
            times[head] = ms;
            head = (head + 1) % times.size();
            count = std::min(count + 1, times.size());
        } else {
            head = count = 0;
        }
        if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0) return;
        const float scale = std::min({std::max(.85f, io.DisplaySize.y / 1080.f),
                                      io.DisplaySize.x / 312.f, io.DisplaySize.y / 144.f});
        const float left = std::round(io.DisplaySize.x - 300.f * scale);
        auto at = [=](float x, float y) { return ImVec2(left + x * scale, (12.f + y) * scale); };
        // The game HUD is already rendered. Keep the Guide above this panel and never take focus.
        auto* draw = ImGui::GetBackgroundDrawList();
        constexpr ImU32 white = IM_COL32(238, 250, 255, 255), cyan = IM_COL32(100, 222, 255, 255);
        constexpr ImU32 muted = IM_COL32(172, 211, 240, 255), amber = IM_COL32(255, 192, 112, 255);
        const ImVec2 panel[] = {at(12,0), at(288,0), at(288,104), at(276,116), at(0,116), at(0,12)};
        draw->AddConvexPolyFilled(panel, 6, IM_COL32(4, 17, 49, 222));
        draw->AddPolyline(panel, 6, IM_COL32(118, 192, 255, 190), ImDrawFlags_Closed, scale);
        draw->AddLine(at(12,1), at(82,1), cyan, 2.f * scale);
        draw->AddLine(at(147,10), at(141,28), IM_COL32(100, 188, 255, 160), scale);

        if (!font) font = ImGui::GetFont();
        auto label = [&](float x, float y, float size, ImU32 color, const char* value, bool right = false) {
            const float width = font->CalcTextSizeA(size, 10000.f, 0, value).x;
            draw->AddText(font, size * scale, at(right ? x - width : x, y), color, value);
            return width;
        };
        char rate[24] = "--", interval[24] = "--", mode[40];
        if (std::isfinite(fps) && fps > 0) std::snprintf(rate, sizeof(rate), "%.1f", fps);
        if (count) std::snprintf(interval, sizeof(interval), "%.1f", ms);
        const float width = label(14, 3, 29, white, rate);
        label(20 + width, 12, 18, cyan, "FPS");
        const float unit = label(274, 12, 18, cyan, "ms", true);
        label(268 - unit, 3, 29, white, interval, true);

        // A fixed vertical scale makes spikes comparable across frame limits.
        constexpr float ceiling = 50.f;
        auto y = [=](float value) { return 89.f - std::min(value, ceiling) * (52.f / ceiling); };
        draw->AddRectFilled(at(14,36), at(274,90), IM_COL32(1, 9, 28, 180));
        constexpr ImU32 grid = IM_COL32(79, 145, 216, 72);
        for (int i = 0; i <= 6; ++i)
            draw->AddLine(at(14 + i * (260.f / 6),36), at(14 + i * (260.f / 6),90), grid, scale);
        for (int i = 0; i <= 3; ++i) {
            const float line = y(i * (ceiling / 3));
            draw->AddLine(at(14,line), at(274,line), grid, scale);
        }
        label(14, 93, 17, muted, "0 - 50 ms");
        if (cap > 1) {
            const float target = 1000.f / cap;
            std::snprintf(mode, sizeof(mode), "Target %.1f ms", target);
            label(274, 93, 17, amber, mode, true);
            if (target <= ceiling)
                for (int x = 14; x < 274; x += 10)
                    draw->AddLine(at(float(x),y(target)), at(float(x+5),y(target)), amber, scale);
        } else {
            label(274, 93, 17, muted, cap ? "Display refresh" : "Uncapped", true);
        }
        if (count) {
            ImVec2 previous;
            for (size_t i = 0; i < count; ++i) {
                const size_t index = (head + times.size() - count + i) % times.size();
                const float x = 273.f - (count - 1 - i) * (258.f / (times.size() - 1));
                const auto point = at(x, y(times[index]));
                // A joined polyline can extend a sharp hitch far beyond its real peak.
                if (i) draw->AddLine(previous, point, cyan, 1.75f * scale);
                if (times[index] > ceiling) draw->AddCircleFilled(point, 2.f * scale, amber);
                previous = point;
            }
            draw->AddCircleFilled(previous, 2.6f * scale, ms > ceiling ? amber : white);
        }
    }
};
} // namespace crackdown
