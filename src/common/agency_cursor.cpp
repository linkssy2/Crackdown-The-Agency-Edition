#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include "app/host_window.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "agency_cursor.h"

namespace crackdown {
namespace {
#ifdef _WIN32
HCURSOR cursor = nullptr;
#else
SDL_Cursor* cursor = nullptr;
#endif
constexpr int size = 40, tip = 3;

// Distances in cursor pixels. The tip, left edge and notched stem form a
// conventional arrow even against the glowing blue native menu highlights.
struct Point { float x, y; };
float Distance(Point p, Point a, Point b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}

uint32_t Sample(Point p) {
    constexpr Point arrow[] = {{tip + .5f, tip + .5f}, {29, 22}, {17.5f, 22.5f},
                               {23.5f, 33.5f}, {18.5f, 36}, {12.5f, 25}, {4, 32.5f}};
    float edge = size;
    bool inside = false;
    Point a = arrow[6];
    for (Point b : arrow) {
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y))
            inside = !inside;
        edge = std::min(edge, Distance(p, a, b));
        a = b;
    }
    if (!inside && edge > 2.f) return 0;
    if (!inside && edge > .8f) return 0xFF04102C;
    if (edge < .85f) return 0xFFF3FCFF;
    if (edge < 1.55f) return 0xFF45DFFF;

    // Keep the Agency diamond legible at native size with a split cyan ring.
    const Point q{std::abs(p.x - 11.5f), std::abs(p.y - 18.5f)};
    const float r = std::hypot(q.x, q.y);
    if (q.x + q.y < 3.75f) return q.x + q.y < 2.f ? 0xFF0049C8 : 0xFFF3FCFF;
    if (std::abs(r - 5.f) < .7f && q.x > 1.5f) return 0xFF5CF5FF;
    if (r < 6.f) return 0xFF031A55;

    // A light-catching bevel along the spine and two stripes across the tail.
    const float tail = p.y + .5f * p.x;
    if (std::abs(tail - 39) < .7f || std::abs(tail - 42) < .7f) return 0xFF64FAFF;
    const float spine = p.x - (tip + .5f) - .53f * (p.y - (tip + .5f));
    if (p.y < 18 && std::abs(spine) < .5f) return 0xFF46CAFF;
    return spine > 0 && p.y < 23 ? 0xFF0876ED : 0xFF08266F;
}

// CreateIconIndirect takes premultiplied BGRA. Average 4x4 samples once at
// initialization so the diagonals and small emblem stay smooth at native size.
uint32_t Pixel(int x, int y) {
    unsigned a = 0, r = 0, g = 0, b = 0;
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
        const uint32_t c = Sample({x + (i + .5f) / 4, y + (j + .5f) / 4});
        a += c >> 24; r += (c >> 16) & 255; g += (c >> 8) & 255; b += c & 255;
    }
#ifdef _WIN32
    return (a / 16 << 24) | (r / 16 << 16) | (g / 16 << 8) | (b / 16);
#else
    // SDL accepts straight alpha. Every contributing sample is opaque.
    if (!a) return 0;
    return (a / 16 << 24) | (r * 255 / a << 16) | (g * 255 / a << 8) | (b * 255 / a);
#endif
}
}
void InitializeAgencyCursor() {
    if (cursor) return;
#ifdef _WIN32
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB};
    uint32_t* pixels = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    if (!color) return;
    // CreateBitmap requires each monochrome scan line to be WORD-aligned.
    constexpr int mask_pitch = ((size + 15) / 16) * 2;
    uint8_t mask_bits[size * mask_pitch]{};
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        const uint32_t pixel = Pixel(x, y);
        pixels[y * size + x] = pixel;
        if (!(pixel >> 24)) mask_bits[y * mask_pitch + x / 8] |= uint8_t(0x80u >> (x % 8));
    }
    if (HBITMAP mask = CreateBitmap(size, size, 1, 1, mask_bits)) {
        ICONINFO icon{FALSE, tip, tip, mask, color};
        cursor = static_cast<HCURSOR>(CreateIconIndirect(&icon));
        DeleteObject(mask);
    }
    DeleteObject(color);
#else
    SDL_Surface* surface = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return;
    for (int y = 0; y < size; ++y) {
        auto* row = static_cast<uint8_t*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < size; ++x) reinterpret_cast<uint32_t*>(row)[x] = Pixel(x, y);
    }
    cursor = SDL_CreateColorCursor(surface, tip, tip);
    SDL_DestroySurface(surface);
#endif
}
void DestroyAgencyCursor() {
#ifdef _WIN32
    if (cursor) DestroyCursor(cursor);
#else
    if (cursor) {
        if (SDL_GetCursor() == cursor) SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(cursor);
    }
    SDL_ShowCursor();
#endif
    cursor = nullptr;
}
bool AgencyCursorMessage(uint32_t message, intptr_t flags, intptr_t* result, bool hidden) {
    if (message != WM_SETCURSOR || LOWORD(flags) != HTCLIENT) return false;
#ifdef _WIN32
    SetCursor(hidden ? nullptr : cursor ? cursor : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
#else
    if (hidden) {
        if (SDL_CursorVisible()) SDL_HideCursor();
    } else {
        if (cursor && SDL_GetCursor() != cursor) SDL_SetCursor(cursor);
        if (!SDL_CursorVisible()) SDL_ShowCursor();
    }
#endif
    if (result) *result = 1;
    return true;
}
}  // namespace crackdown
