#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

#include "app/app.h"
#include "gpu/geometry_trial.h"
#include "gpu/shader_object.h"
#include "gpu/state.h"

namespace crackdown {

inline bool HighestParticleVertex(const gpu::DrawArgs& draw, uint32_t& highest) {
    if (!draw.count || draw.base_vertex) return false;
    if (draw.indices) {
        // Bound every possible future index without reading mutable guest index memory.
        if (draw.index32) return false;
        highest = UINT16_MAX;
    } else {
        const uint64_t end = uint64_t(draw.start) + draw.count - 1;
        if (end > (1u << 24)) return false;  // all admitted IDs convert exactly to binary32
        highest = uint32_t(end);
    }
    return true;
}

// These complete vfx_shaders.spk vertex programs index every attribute by floor(vertex ID / 4).
// Admit only the observed constant and descriptor arrangement. Leave the origin and all fetch metadata intact.
inline gpu::VertexStreamBounds BoundParticleVertexStreams(const gpu::State& state, const gpu::DrawArgs& draw,
                                          std::span<gpu::StreamFetch> streams, std::span<uint8_t> float_banks) {
    if (draw.prim != gpu::kPrimQuadList || !state.vs || !state.consts ||
        float_banks.size() != 512 * 16) return {};
    const gpu::Shader& vs = *state.vs;
    if (vs.stage != gpu::ShaderStage::Vertex || vs.info.unknown || vs.info.memexport ||
        !vs.info.fetch_anywhere || vs.info.fetches.size() != streams.size()) return {};
    unsigned reg, component, first_instruction;
    uint32_t stride = 48;
    static constexpr uint32_t four_formats[] = {0xe5, 6, 6, 0xf9};
    static constexpr uint32_t two_formats[] = {0xe0, 6};
    std::span<const uint32_t> formats;
    if (vs.hash == 0xFBBC9D6C66C48432ull && vs.code.size() == 300) {
        reg = 254; component = 3; first_instruction = 13;
    } else if (vs.hash == 0xA7EC6CD42A3A6367ull && vs.code.size() == 348) {
        reg = 252; component = 1; first_instruction = 14;
    } else if (vs.hash == 0x0DF12F511413E4F3ull && vs.code.size() == 315) {
        reg = 252; component = 1; first_instruction = 14;
        formats = four_formats;
    } else if (vs.hash == 0x286564D48BD3676Aull && vs.code.size() == 321) {
        reg = 254; component = 3; first_instruction = 14;
        formats = four_formats;
    } else if (vs.hash == 0xB2B1754CE5CD02D8ull && vs.code.size() == 402) {
        reg = 252; component = 1; first_instruction = 16;
        formats = four_formats;
    } else if (vs.hash == 0x98812034E42F372Aull && vs.code.size() == 441) {
        reg = 253; component = 1; first_instruction = 17;
        formats = four_formats;
    } else if (vs.hash == 0x3F5B96E126F5EE6Aull && vs.code.size() == 162) {
        reg = 255; component = 1; first_instruction = 7;
        formats = two_formats;
        stride = 12;
    } else {
        return {};
    }
    // The threaded recorder retains exactly these marked pairs of float registers.
    uint32_t highest;
    if (streams.size() != (formats.empty() ? 4 : formats.size()) ||
        !(vs.info.constants[reg / 128] & (uint64_t(1) << ((reg / 2) % 64))) ||
        !HighestParticleVertex(draw, highest)) return {};

    const auto& first = streams.front();
    if (!first.data || first.first || !first.size) return {};
    uint32_t max_offset = 0;
    for (size_t i = 0; i < streams.size(); ++i) {
        const auto& stream = streams[i];
        const auto& fetch = vs.info.fetches[i];
        if (!fetch.anywhere || fetch.address != first_instruction + i || stream.data != first.data ||
            stream.first || stream.size != first.size || stream.endian != first.endian ||
            stream.fetch.stride != stride || stream.fetch.address >= stride || (stream.fetch.address & 3) ||
            (!formats.empty() && stream.fetch.format != formats[i])) return {};
        max_offset = std::max(max_offset, stream.fetch.address);
    }
    // The generated raw vertex decoder issues four dword loads even for a short attribute.
    const uint64_t end = (highest / 4) * stride + max_offset + 16;
    if (end >= first.size) return {};
    // The guest can update its banks while submitting. Prove the bound on the bytes the backend will capture.
    std::memcpy(float_banks.data(), state.consts, float_banks.size());
    const uint8_t* scale = float_banks.data() + reg * 16 + component * 4;
    if (scale[0] != 0x3E || scale[1] != 0x80 || scale[2] || scale[3]) return {};
    const uint32_t original = first.size;
    for (auto& stream : streams) stream.size = uint32_t(end);
    return {original, uint32_t(end)};
}

// Mesh particle programs from vfx_shaders.spk. Four fetches read a particle, the rest read its mesh vertex.
template<bool tight_mesh, bool compare = false>
inline gpu::VertexStreamBounds MeshParticleVertexStreams(const gpu::State& state, const gpu::DrawArgs& draw,
        std::span<gpu::StreamFetch> streams, std::span<uint8_t> float_banks) {
    if (draw.prim != gpu::kPrimTriangleList || !state.vs || !state.consts ||
        (streams.size() != 7 && streams.size() != 8) || float_banks.size() != 512 * 16) return {};
    const auto& vs = *state.vs;
    const bool extra = streams.size() == 8;
    if (extra ? (vs.hash != 0xDBC5CF0CFA4D19E2ull || vs.code.size() != 510)
              : (vs.hash != 0xDBE70E14E2CE9667ull || vs.code.size() != 417)) return {};
    uint32_t highest;
    if (vs.stage != gpu::ShaderStage::Vertex || vs.info.unknown || vs.info.memexport ||
        !vs.info.fetch_anywhere || vs.info.fetches.size() != streams.size() ||
        !(vs.info.constants[0] & (uint64_t(1) << 32)) || !HighestParticleVertex(draw, highest)) return {};

    const auto& particles = streams[0];
    const auto& mesh = streams[4];
    if (!particles.data || !mesh.data || particles.data == mesh.data ||
        uint64_t(particles.size) + mesh.size > UINT32_MAX) return {};
    constexpr std::array<uint32_t, 7> offsets = {0, 8, 12, 16, 0, 16, 24};
    constexpr std::array<uint32_t, 8> extra_offsets = {0, 8, 12, 16, 0, 12, 16, 24};
    constexpr std::array<uint32_t, 8> extra_formats = {0xe5, 6, 6, 0xf9, 0xf9, 0x47, 0xe5, 6};
    for (size_t i = 0; i < streams.size(); ++i) {
        const auto& s = streams[i];
        const auto& group = i < 4 ? particles : mesh;
        const auto& fetch = vs.info.fetches[i];
        if (!fetch.anywhere || fetch.address != (extra ? 23 : 18) + i || s.first || !s.size ||
            s.data != group.data || s.size != group.size || s.endian != group.endian ||
            s.fetch.stride != (i < 4 ? 48u : 28u) || s.fetch.address != (extra ? extra_offsets[i] : offsets[i]) ||
            (extra && s.fetch.format != extra_formats[i])) return {};
    }

    std::memcpy(float_banks.data(), state.consts, float_banks.size());
    auto word = [&](size_t component) {
        const uint8_t* p = float_banks.data() + 64 * 16 + component * 4;
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
    };
    if (word(2) != std::bit_cast<uint32_t>(0.5f)) return {};
    if (extra) {
        // Fetches 23..26 use floor(ID * c64.y). The exact power-of-two
        // upper bound includes product rounding and all four raw dwords.
        // Leave the complete four-attribute mesh and its addressing intact.
        // The 27-vertex effect is backed by a 36-row allocation.
        struct Effect { uint32_t rows; float width, reciprocal; };
        static constexpr std::array<Effect, 3> effects{{
            {144, 144.f, 1.f / 144.f}, {36, 27.f, 1.f / 27.f}, {9, 9.f, 1.f / 9.f}}};
        if (highest > UINT16_MAX) return {};
        const uint32_t width = word(0), reciprocal = word(1);
        const auto effect = std::find_if(effects.begin(), effects.end(), [&](const Effect& e) {
            return e.rows * 28 == mesh.size && std::bit_cast<uint32_t>(e.width) == width &&
                   std::bit_cast<uint32_t>(e.reciprocal) == reciprocal;
        });
        if (effect == effects.end()) return {};
        const uint32_t end = (highest / std::bit_floor(uint32_t(effect->width))) * 48 + 16 + 16;
        const uint32_t original = particles.size;
        if (end >= original || !gpu::GeometryTrialTightMesh(tight_mesh, original - end)) return {};
        for (auto& s : streams.first(4)) s.size = end;
        return {original + mesh.size, end + mesh.size};
    }
    // These observed widths have exactly these binary32 reciprocal constants. Reject every other bit pattern.
    struct Shape { uint32_t width, width_bits, reciprocal_bits, last_uint16_particle; };
    static constexpr auto shapes = [] {
        constexpr std::array widths{12u, 24u, 48u, 96u, 108u, 216u, 324u, 432u, 648u, 1296u};
        std::array<Shape, widths.size()> result{};
        for (size_t i = 0; i < result.size(); ++i) {
            const float width = float(widths[i]);
            // For uint16 IDs and widths >= 12 the product is below 5462. Binary32 reciprocal and
            // product rounding together shift it by less than 0.001. One extra record covers both.
            result[i] = {widths[i], std::bit_cast<uint32_t>(width), std::bit_cast<uint32_t>(1.0f / width),
                         UINT16_MAX / widths[i] + 1};
        }
        return result;
    }();
    const uint32_t width_bits = word(0), reciprocal_bits = word(1);
    const auto shape = std::find_if(shapes.begin(), shapes.end(), [&](const Shape& s) {
        return s.width_bits == width_bits && s.reciprocal_bits == reciprocal_bits;
    });
    if (shape == shapes.end()) return {};
    // ID * reciprocal <= ID / bit_floor(width). The RHS is exactly representable for the admitted ID domain,
    // so rounding the LHS to binary32 cannot exceed it. Widened restart (-1) clamps to particle zero.
    const uint32_t last_particle = highest == UINT16_MAX ? shape->last_uint16_particle :
                                                           highest / std::bit_floor(shape->width);
    // frac(product) is in [0,1] after rounding, including for -1. Multiplication by width plus 0.5
    // cannot exceed the exactly representable width + 0.5, so the floored mesh index is at most width.
    const uint32_t particle_end = last_particle * 48 + 16 + 16;
    uint32_t mesh_end = shape->width * 28 + 24 + 16;
    if constexpr (tight_mesh || compare) {
        // Tightly sized meshes must use FLOAT3, FLOAT2 and 8_8_8_8.
        // The decoder consumes 12, 8 and 4 bytes at offsets 0, 16 and 24. Its extra
        // raw dwords do not contribute to these formats. Keep this entire mesh allocation.
        // For these upward-rounded reciprocals, uint16 IDs (and widened -1) select mesh
        // indices 0..width-1 under both fused and separate multiply/add (exhaustively tested).
        if (highest <= UINT16_MAX && mesh.size == shape->width * 28 &&
            (streams[4].fetch.format & 63) == 57 &&
            (streams[5].fetch.format & 63) == 37 && (streams[6].fetch.format & 63) == 6 &&
            particle_end < particles.size && gpu::GeometryTrialTightMesh(tight_mesh, particles.size - particle_end))
            mesh_end = mesh.size;
    }
    const uint32_t before = particles.size + mesh.size, after = particle_end + mesh_end;
    if (particle_end > particles.size || mesh_end > mesh.size || after >= before) return {};
    for (size_t i = 0; i < streams.size(); ++i) streams[i].size = i < 4 ? particle_end : mesh_end;
    return {before, after};
}

template<bool tight_mesh, bool compare = false>
inline gpu::VertexStreamBounds AllParticleVertexStreams(const gpu::State& state, const gpu::DrawArgs& draw,
        std::span<gpu::StreamFetch> streams, std::span<uint8_t> float_banks) {
    if (draw.prim == gpu::kPrimTriangleList) return MeshParticleVertexStreams<tight_mesh, compare>(state, draw, streams, float_banks);
    return BoundParticleVertexStreams(state, draw, streams, float_banks);
}

inline constexpr auto BoundMeshParticleVertexStreams = MeshParticleVertexStreams<false>;
inline constexpr auto BoundAllParticleVertexStreams = AllParticleVertexStreams<false>;

inline app::VertexCapture SelectParticleCapture(app::Renderer renderer) {
#ifdef _WIN32
    const bool d3d12_default = renderer == app::Renderer::D3D12;
    const bool bound_streams = d3d12_default || renderer == app::Renderer::D3D11 || renderer == app::Renderer::Vulkan;
#else
    constexpr bool d3d12_default = false;
    const bool bound_streams = renderer == app::Renderer::Vulkan;
#endif
    // All three shader targets use the same mesh index arithmetic and format widths.
    const char* bounds = std::getenv("XEX_PARTICLE_STREAM_BOUNDS");
    const bool billboards = bounds && *bounds ? std::strcmp(bounds, "1") == 0 : bound_streams;
    const char* mesh = std::getenv("XEX_MESH_PARTICLE_BOUNDS");
    const bool mesh_particles = mesh && *mesh ? std::strcmp(mesh, "1") == 0 : bound_streams;
    app::VertexCapture capture{d3d12_default};
#ifdef _WIN32
    // CPU comparisons and page tracking are independent of D3D12 fenced uploads.
    capture.wide_span_comparisons = bound_streams;
    capture.track_span_writes = bound_streams;
#endif
    const char* tight = std::getenv("XEX_TIGHT_MESH_PARTICLES");
    if (mesh_particles && d3d12_default && gpu::GeometryTrialActive())
        capture.direct_bounds = billboards ? AllParticleVertexStreams<false, true> : MeshParticleVertexStreams<false, true>;
    else if (mesh_particles && bound_streams && (!tight || !*tight || std::strcmp(tight, "1") == 0))
        capture.direct_bounds = billboards ? AllParticleVertexStreams<true> : MeshParticleVertexStreams<true>;
    else if (mesh_particles) capture.direct_bounds = billboards ? BoundAllParticleVertexStreams : BoundMeshParticleVertexStreams;
    else if (billboards) capture.direct_bounds = BoundParticleVertexStreams;
    return capture;
}

}  // namespace crackdown
