#pragma once
#include "cpu/ppc_ops.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

// Pure HUD copies of the original impact-classification arithmetic. These do
// not invoke damage, select an assisted target, or modify native part state.
namespace free_aim_parts {
using Point = std::array<float, 3>;
using Matrix = std::array<std::array<float, 4>, 4>;
struct Descriptor { Point world; uint8_t type; };
inline PPCVec Vector(const Point& p) { return (PPCVec)PPCf32x4{0, p[2], p[1], p[0]}; }
inline PPCVec Splat(float v) { return (PPCVec)PPCf32x4{v, v, v, v}; }
inline Point PointOf(PPCVec v) {
    const auto f = (PPCf32x4)v;
    return {f[3], f[2], f[1]};
}
inline Point Hit(const Point& start, const Point& end, float fraction) {
    // 82576804..1C deliberately uses separate multiply and add, not an FMA.
    return PointOf(ppc_vaddfp(Vector(start), ppc_vmulfp(ppc_vsubfp(Vector(end), Vector(start)), Splat(fraction))));
}
inline Point World(const Point& local, const Matrix& matrix) {
    const auto row = [&](unsigned i) {
        const auto& m = matrix[i];
        return (PPCVec)PPCf32x4{m[3], m[2], m[1], m[0]};
    };
    // 8239A140/154/158: z, then y, then x, each with the original VMADD.
    auto result = ppc_vmaddfp(row(2), Splat(local[2]), row(3));
    result = ppc_vmaddfp(row(1), Splat(local[1]), result);
    return PointOf(ppc_vmaddfp(row(0), Splat(local[0]), result));
}
inline uint32_t Car(std::span<const Descriptor> descriptors, const Point& hit,
                    const Point& direction, uint32_t initial, bool engine_allowed,
                    std::span<const bool> eligible = {}) {
    // 824D3C60..3EDC, stopping before any damage/type dispatch. The native
    // ordered tests choose the last qualifying descriptor, not the nearest.
    uint32_t selected = initial;
    for (uint32_t i = 0; i < descriptors.size(); ++i) {
        // HUD-only candidate filtering preserves native indices and ordering.
        // With no filter this remains the unchanged impact-classifier prefix.
        if (!eligible.empty() && (i >= eligible.size() || !eligible[i])) continue;
        auto delta = ppc_vsubfp(Vector(descriptors[i].world), Vector(hit));
        const uint8_t type = descriptors[i].type;
        if (type == 5) {
            const auto dot = ppc_vmsum3fp(Vector(direction), delta);
            delta = ppc_vsubfp(delta, ppc_vmulfp(ppc_vmulfp(Vector(direction), Splat(.75f)), dot));
        }
        const float distance = ((PPCf32x4)ppc_vmsum3fp(delta, delta))[3];
        if (type != 5 && distance < .25f) selected = i;
        else if (type == 5 && distance < std::bit_cast<float>(0x3C23D70Bu) && engine_allowed) return i;
        else if (type == 6 && distance < 1.5625f) selected = i;
    }
    return selected;
}
// The pointer is a sightline. The collision can be on a fender slightly
// in front of the tire center. Test the visible side only, and never let
// the broad passenger sphere override the wheel under the pointer.
inline uint32_t CarIndicator(std::span<const Descriptor> parts, const Point& hit,
                            const Point& direction, std::span<const bool> eligible) {
    const auto original = Car(parts, hit, direction, 0, true, eligible);
    if (original && parts[original].type == 5) return original; // fuel cap
    uint32_t wheel = 0, seat = 0;
    float nearestWheel = .55f * .55f, nearestSeat = .25f;
    for (unsigned i = 1; i < parts.size() && i < eligible.size(); ++i) {
        if (!eligible[i] || (parts[i].type != 4 && parts[i].type != 6)) continue;
        const auto toPart = ppc_vsubfp(Vector(parts[i].world), Vector(hit));
        const auto along = ppc_vmsum3fp(Vector(direction), toPart);
        const auto offset = ppc_vsubfp(toPart, ppc_vmulfp(Vector(direction), along));
        const float depth = ((PPCf32x4)along)[3];
        const float distance2 = ((PPCf32x4)ppc_vmsum3fp(offset, offset))[3];
        // Positive depth puts the tire behind the fender hit. Only these
        // recessed tires get the extra .05 of lateral HUD tolerance.
        if (parts[i].type == 4 && std::abs(depth) < .5f && distance2 < nearestWheel &&
            (distance2 < .25f || depth > 0.f)) {
            nearestWheel = distance2;
            wheel = i;
        }
        if (parts[i].type == 6 && depth >= -.5f && depth * depth + distance2 < 1.5625f &&
            distance2 < nearestSeat) {
            nearestSeat = distance2;
            seat = i;
        }
    }
    if (wheel && nearestWheel < .25f) return wheel;
    return seat ? seat : wheel;
}
// Only for a body hit. The upper window sprite can light without turning
// an empty seat into a passenger. Measure along the car's own axes so the
// cabin follows the wheelbase and pitch, including on hills.
inline bool Cabin(std::span<const Descriptor> parts, const Point& hit,
                  const Point& up, const Point& forward) {
    if (parts.empty() || parts[0].type != 0) return false;
    const auto along = [&](const Point& point, const Point& axis) {
        auto delta = ppc_vsubfp(Vector(point), Vector(parts[0].world));
        return ((PPCf32x4)ppc_vmsum3fp(delta, Vector(axis)))[3];
    };
    if (!(along(hit, up) >= .20f)) return false;
    unsigned wheels = 0;
    bool seats = false;
    float front = 0, rear = 0;
    for (const auto& part : parts) {
        if (part.type == 6) seats = true;
        if (part.type != 4) continue;
        ++wheels;
        const float z = along(part.world, forward);
        if (z < rear) rear = z;
        if (z > front) front = z;
    }
    const float z = along(hit, forward);
    return seats && wheels >= 4 && rear < -.5f && front > .5f && z >= .8f * rear && z <= .8f * front;
}
inline int Actor(uint32_t region) {
    // 822DBF08 bone tests and 822DEB88 descriptor order.
    switch (region) {
    case 0: case 1: return 0;
    case 4: return 1;
    case 9: return 2;
    case 10: return 3;
    case 7: return 4;
    case 8: return 5;
    default: return -1;
    }
}
}
