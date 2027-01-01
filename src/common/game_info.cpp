#include "app/app.h"
#include "title_update.h"
#include "input.h"
#include "pc_save.h"
#include "downloadable_content.h"
#include "../game/coop_cache.h"
#include "../game/achievement_menu.h"
#include "rexliveless.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#else
#include "app/host_events.h"
#include "app/host_window.h"
#endif
#include "intro_skip.h"
#include "rendering.h"
#include "storage_trace.h"
#include "settings_menu.h"
#include "input_bindings.h"
#include "mouse_input.h"
#include "native_menu_assets.h"
#include "frame_rate.h"
#include "graphics_quality.h"
#include <toml++/toml.hpp>
#include "../game/distant_layout.h"
#include "../game/building_slots.h"
#include "xdk/indexed_draw.h"
#include "world_glow.h"
#include "kernel/resource_preload.h"
#include "hd_buttons.h"
#include "hd_assets.h"
#include "hd_ui.h"
#include "presentation.h"
#include "shadow_resolution.h"
#include "water_resolution.h"
#include "world_lighting.h"
#include "gpu/vertex_shader_adjustment.h"
#include "city_shader_warmup.h"
#include "garage_depth.h"
#include "local_lighting.h"
#include "gpu/backend.h"
#include "world_coordinates.h"
#include "world_quad.h"
#include "world_effects.h"
#include "shader_archive.h"
#include "particle_stream_bounds.h"
#include "gpu/shader_object.h"
#include "gpu/state.h"
#include "gpu/compiler.h"
#include "gpu/texture_sharpness.h"
#include "gpu/xenos_format.h"
#ifdef _WIN32
#include "rigid_tile_cull.h"
#endif
#include <algorithm>
#include <fstream>
#include <unordered_map>
#include "kernel/kernel.h"
#include "xam/xam.h"
#include "core/diag.h"

void BindLocalAppearance(PPCContext& ctx, uint8_t* base) {
    crackdown::judge_dredd::Bind(ctx, base);
}

namespace {
// The movie decoder recycles the planar Y/Cr/Cb buffers when switching clips.
bool MoviePlane(const xenos::TextureFetch& t) {
    return t.format == xenos::TexFormat::k_8 && !t.tiled && t.endian == xenos::Endian::None &&
           t.dimension == xenos::Dimension::D2 && t.stacked_layers == 1 && !t.mip_base && !t.mip_max &&
           ((t.width == 1280 && t.height == 720 && t.pitch == 1280) ||
            (t.width == 640 && t.height == 360 && t.pitch == 768));
}

// The shader prewarmer already reads this bank after game: mounts. With prewarming
// disabled, the first world draw requesting a material bias initializes the same registry.
const auto& WorldMaterialShaders(const std::vector<uint8_t>* loaded = nullptr) {
    static const auto bank = [loaded] {
        std::unordered_multimap<uint64_t, std::vector<uint32_t>> shaders;
        std::vector<uint8_t> bytes;
        if (!loaded && !kernel::ReadGameFile("game:/ScreenRenderer/RTWUberShader.bin", bytes, 4u << 20)) return shaders;
        crackdown::VisitShaderBank(loaded ? *loaded : bytes, [&](bool vertex, const uint32_t* code, size_t words) {
            if (vertex) return;
            const uint64_t key = gpu::Hash64(code, words * sizeof(*code));
            const auto [first, end] = shaders.equal_range(key);
            if (std::none_of(first, end, [&](const auto& entry) {
                    return entry.second.size() == words && std::equal(entry.second.begin(), entry.second.end(), code);
                })) shaders.emplace(key, std::vector<uint32_t>(code, code + words));
        });
        return shaders;
    }();
    return bank;
}

uint32_t WorldMaterialTextures(const gpu::State& s) {
    if (!s.ps || !s.vs || s.Reg(gpu::kRbSurfaceInfo) != 0x14010500 || s.Reg(gpu::kRbColorInfo) != 0 ||
        s.Reg(gpu::kRbDepthInfo) != 0x000103D0 || !(s.Reg(gpu::kRbColorMask) & 7) ||
        !(s.Reg(gpu::kRbDepthControl) & 2)) return 0;
    // Shader objects are immutable for the life of the title. Match the shipped RTW bank in full.
    thread_local const gpu::Shader* previous = nullptr;
    thread_local bool matched = false;
    if (previous != s.ps) {
        previous = s.ps;
        const auto [first, end] = WorldMaterialShaders().equal_range(s.ps->hash);
        matched = std::any_of(first, end, [&](const auto& entry) { return entry.second == s.ps->code; });
    }
    // RTWUberShader.fx: s1 Diffuse_map/WindowTexBase, s4 Detail_map/WindowTexFront.
    return matched ? (1u << 1) | (1u << 4) : 0;
}

bool SharedDepthNormal(const gpu::State& s, std::span<const gpu::Rect, 2> tiles) {
    const auto& top = tiles[0];
    const auto& bottom = tiles[1];
    if (top.x1 != 0 || top.y1 != 0 || top.x2 != 1280 || top.y2 != 484 ||
        bottom.x1 != 0 || bottom.y1 != 480 || bottom.x2 != 1280 || bottom.y2 != 720)
        return false;
    if (!s.vs || !s.ps || !s.tile_target ||
        s.Reg(gpu::kRbSurfaceInfo) != 0x14010500 || s.Reg(gpu::kRbColorInfo) != 0 ||
        s.Reg(gpu::kRbDepthInfo) != 0x000103D0 || s.Reg(gpu::kRbColorMask) != 0xF)
        return false;
    // RTWUberShader's two verified untextured geometry variants and its normal-output pixel shader.
    return s.ps->hash == 0x4343E40152967012ull && s.ps->code.size() == 18 &&
           ((s.vs->hash == 0x05FD6D27D0E1986Eull && s.vs->code.size() == 78) ||
            (s.vs->hash == 0x69FD78A44F9613F2ull && s.vs->code.size() == 93));
}

constexpr gpu::WorldLayout kWorld{{0, 0, 1280, 484}, {0, 480, 1280, 720},
                                  0x14010500, 0, 0x000103D0, crackdown::WorldCoordinates,
                                  crackdown::WorldQuad, crackdown::WorldLighting, crackdown::WorldEffect};

void VisitArchivedShaders(const std::function<void(bool, const uint32_t*, size_t)>& visit) {
    std::vector<uint8_t> bytes;
    size_t containers = 0, banks = 0;
    constexpr const char* world_bank = "game:/ScreenRenderer/RTWUberShader.bin";
    for (const char* file : {world_bank, "game:/boundshaders.bsh", "game:/vfx_shaders.spk"}) {
        if (!kernel::ReadGameFile(file, bytes, 4u << 20)) continue;
        if (file == world_bank) WorldMaterialShaders(&bytes);
        containers += crackdown::VisitShaderBank(bytes, visit);
        ++banks;
    }
    // The Free-For-All effects bank lives in the verified pack, outside game:.
    if (!crackdown::verified_free_for_all.empty()) {
        const auto bank = std::filesystem::path(crackdown::verified_free_for_all) / "vfx_shaders_dlc.spk";
        std::ifstream file(bank, std::ios::binary | std::ios::ate);
        if (file && file.tellg() == 44472) {
            bytes.resize(44472);
            file.seekg(0);
            if (file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) &&
                app::Sha1(bytes) == "77f4f80002c70d3f7a27510288ce7228702ee90f") {
                containers += crackdown::VisitShaderBank(bytes, visit);
                ++banks;
            }
        }
    }
    const auto& image = kernel::LoadedImage();
    size_t embedded = 0;
    for (const auto& section : image.sections) {
        if (!(section.flags & xex::kInitialized) || (section.flags & xex::kExecute) ||
            !image.Contains(section.va, section.size)) continue;
        embedded += crackdown::VisitShaderContainers({image.Ptr(section.va), section.size}, visit);
    }
    LOGR("Crackdown: indexed %zu shader containers from %zu banks and %zu from static image data", containers, banks, embedded);
}

void Initialize() {
    gpu::g_vertex_shader_adjustment.store(crackdown::SphericalLightProjection, std::memory_order_release);
    crackdown::WarmHdButtons();
    crackdown::InitializeIntroSkip();
    if (diag::Enabled()) crackdown::InitializeStorageTrace();
}
// The three far-vehicle batches and the two secondary batches share two
// helpers. Leave their population updates and full vehicle draws untouched.
bool SkipTrafficProxies(uint32_t caller, uint32_t primitive, uint32_t vertex, uint32_t index, uint32_t count) {
    if (vertex || index) return false;
    if (caller == crackdown::ImageValue(0x825A2DFC, 0x8260E8EC) && primitive == 13 && diag::Perf()) {
        static thread_local unsigned pass;
        if (pass++ % 240 == 0) LOGR("Crackdown sphere light pass submitted=%u", count / 4);
    }
    const bool main = caller == crackdown::ImageValue(0x8233AD60, 0x8236FF98) && primitive == 6;
    const bool secondary = caller == crackdown::ImageValue(0x823BDF78, 0x823FED80) && primitive == 4;
    if (!main && !secondary) return false;
    static std::atomic_flag reported[2]{};
    if (!reported[secondary].test_and_set(std::memory_order_relaxed))
        LOGR("Crackdown city test skipped traffic proxy caller=%08X primitive=%u", caller, primitive);
    return true;
}

// SetStreamSource records the full VB at device + 0x2F94 and writes its
// remaining size to the fetch constant. Recover the offset only for a live
// world allocation, and cross-check both words against the original setter.
bool WorldVertexSource(uint32_t device, uint32_t stream, uint32_t fetch, uint32_t remaining, const uint8_t*& data) {
    if (stream >= 16 || device > UINT32_MAX - 0x2FD8) return false;
    const auto at = device + 0x2F94 + stream * 4;
    if (!mem::IsCommitted(at)) return false;
    const auto vb = kernel::R32(at);
    if (vb < 0x10000 || vb > UINT32_MAX - 32 || (vb & 3) ||
        !mem::IsCommitted(vb + 24) || !mem::IsCommitted(vb + 28)) return false;
    const auto address = kernel::R32(vb + 24);
    if (!crackdown::WorldGeometryRange(address, 1)) return false;
    data = nullptr;
    const auto size = kernel::R32(vb + 28);
    // Both words include fetch flags and endian bits. The setter subtracts
    // the byte offset from the packed word, retaining those flags.
    const auto capacity = size & 0x03FFFFFC;
    const auto bytes = remaining & 0x03FFFFFC;
    const auto offset = size - remaining;
    const auto start = address + offset;
    if (offset > capacity || bytes > capacity - offset || !crackdown::WorldGeometryRange(address & ~3u, capacity) ||
        (start & 0x1FFFFFFF) != fetch || !crackdown::WorldGeometryRange(start & ~3u, bytes)) {
        static std::atomic_flag mismatch{};
        if (!mismatch.test_and_set()) LOGR("Crackdown world stream rejected address=%08X fetch=%08X size=%08X left=%08X",
                                           address, fetch, size, remaining);
        return true;
    }
    if (diag::Perf()) {
        static thread_local uint64_t hits;
        if (++hits == 1 || hits % 1000000 == 0)
            LOGR("Crackdown world vertex fetches=%llu stream=%u bytes=%u", (unsigned long long)hits, stream, bytes);
    }
    data = mem::Base() + (start & ~3u);
    return true;
}

void Loaded() {
    crackdown::tu6 = kernel::LoadedImage().entry == 0x827CF278;
    std::error_code ec;
    const bool native = std::filesystem::is_regular_file(
        std::filesystem::symlink_status(app::StorageDir() / "NativeWorld.txt", ec));
    const auto marker = std::filesystem::symlink_status(app::StorageDir() / "CityDetail.txt", ec);
    if ((native || std::filesystem::is_regular_file(marker)) && crackdown::DistantLayoutMatches({
            {0x8233AD58, 0x8236FF90, 0x80EB0004},
            {0x8233AD5C, 0x8236FF94, 0x4837F29D, 0x483D33FD},
            {0x823BDF6C, 0x823FED74, 0x38800004},
            {0x823BDF70, 0x823FED78, 0x80EB27D4, 0x80EB9C34},
            {0x823BDF74, 0x823FED7C, 0x482FC085, 0x48344615}})) {
        crackdown::city_detail_experiment = true;
        crackdown::ApplyGraphicsQuality(crackdown::saved_quality);
        xdk::g_skip_indexed_draw.store(SkipTrafficProxies, std::memory_order_release);
        LOGR("Crackdown city test enabled");
        if (native && crackdown::DistantLayoutMatches({
                {0x826AF044, 0x827383DC, 0x39640BFA}, {0x826AF05C, 0x827383F4, 0x81450020},
                {0x826AF068, 0x82738400, 0x81250030}, {0x826AF088, 0x82738420, 0x555E00FE},
                {0x826AF0A4, 0x8273843C, 0x552400EC}, {0x826AF0EC, 0x82738484, 0x90EB0014},
                {0x826AF0F4, 0x8273848C, 0x906B0004}, {0x826AF13C, 0x827384D4, 0x7CBDF92E},
                {0x826B1D54, 0x8273B0EC, 0x815E0018}, {0x826B1D5C, 0x8273B0F4, 0x813E001C},
                {0x826B1D64, 0x8273B0FC, 0x7D264850}, {0x826B1D6C, 0x8273B104, 0x554700FE},
                {0x826B1D90, 0x8273B128, 0x7D46F92E}, {0x826B1DA0, 0x8273B138, 0x397D0BE5},
                {0x826B1E1C, 0x8273B1B4, 0x7FDBF92E}, {0x826B1E24, 0x8273B1BC, 0x996A2FD8},
                {0x825A2DF8, 0x8260E8E8, 0x48117201, 0x48134AA9}})) {
            crackdown::native_world_streaming = true;
            xdk::g_vertex_source.store(WorldVertexSource, std::memory_order_release);
            xenos::texture_source.store([](uint32_t page, uint32_t bytes) -> const uint8_t* {
                if (xenos::VirtualAddress(page)) {
                    if (crackdown::WorldGeometryRange(page, bytes)) return mem::Base() + page;
                } else if (page < mem::kPhysicalSize && bytes <= mem::kPhysicalSize - page) {
                    const auto start = mem::VirtualFromPhysical(page);
                    auto at = start;
                    while (at < start + bytes && mem::IsCommitted(at)) at += mem::kPage;
                    if (at >= start + bytes) return mem::Base() + start;
                }
                static std::atomic_flag once{};
                if (!once.test_and_set()) LOGR("Crackdown world texture span rejected page=%08X size=%u", page, bytes);
                return nullptr;
            }, std::memory_order_release);

            if (diag::Perf()) xdk::g_world_glow.store(crackdown::WorldGlow, std::memory_order_release);
        }
    }
    crackdown::ConfigureDownloadableContent(kernel::LoadedImage().title_id, kernel::LoadedImage().entry);
    // Mount once after XAM has verified all installed packs and before resource preload.
    kernel::preload::on_mounted = [](uint64_t available) {
        crackdown::judge_dredd::Mount(crackdown::verified_free_for_all, crackdown::verified_four_play);
        if (!crackdown::native_world_streaming) return;
        if (available >= 3072 * kernel::preload::kMiB) crackdown::PreloadCityBuildings();
        else LOGR("Crackdown world preload skipped: limited available memory");
    };
    gpu::g_material_texture_slots.store(WorldMaterialTextures, std::memory_order_release);
    crackdown::ConfigureRendering();
    crackdown::InitializeFrameRate(app::Get().fps_cap);
    crackdown::active_fov_percent.store(app::Get().fov_percent, std::memory_order_relaxed);
    if (diag::Perf() && crackdown::HighFrameRateSupported()) {
        // Native frame limiter -> Sleep wrapper112-byte frame -> KeDelayExecutionThread.
        diag::native_delay_stack_offset.store(0x68, std::memory_order_relaxed);
        diag::native_delay_returns.store((uint64_t(crackdown::ImageValue(0x82746574, 0x827CFA44)) << 32) |
            crackdown::ImageValue(0x826A78DC, 0x8272FA04), std::memory_order_release);
    }
    crackdown::InitializeNativeMenuAssets();
}
}

namespace crackdown {
bool RequestDesktopQuit() {
#ifdef _WIN32
    auto window = static_cast<HWND>(app::Window());
    return window && PostMessageW(window, WM_CLOSE, 0, 0);
#else
    auto window = static_cast<app::HostWindow>(app::Window());
    return window && app::PostHostMessage(window, WM_CLOSE, 0, 0);
#endif
}
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Crackdown",               // window and splash
    .short_title = L"Crackdown",               // message boxes
    .name = L"Crackdown",                      // window classes, crash dumps, handover event
    .log = "crackdown",                        // log file prefix
    .settings = "settings.toml",
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex with its folders beside it.",
    .images = {{"default.xex", "Crackdown"}},  // each recompiled xex and its exe, for title launches
    .options = {{"native_direct_draws", &crackdown::gNativeDirectDraws, nullptr},
                {"skip_intro", &crackdown::gSavedSkipIntro, nullptr},
                {"show_fps", &crackdown::gShowFps, nullptr},
                {"hd_ui", &crackdown::saved_quality.hd_ui, nullptr},
                {"distant_terrain", nullptr, &crackdown::saved_quality.distant_terrain},
                {"distant_cars", nullptr, &crackdown::saved_quality.distant_cars},
                {"distant_npcs", nullptr, &crackdown::saved_quality.distant_npcs},
                {"view_distance", nullptr, &crackdown::saved_quality.view_distance},
                {"shadow_resolution", nullptr, &crackdown::saved_quality.shadow_resolution},
                {"texture_sharpness", nullptr, &crackdown::saved_quality.texture_sharpness}},
    .load = [](const void* table) {
        crackdown::LoadInputPreferences(table);
        crackdown::LoadGraphicsQuality(*static_cast<const toml::table*>(table));
    },
    .save = crackdown::SaveInputPreferences,
    .init = Initialize, // install title wrappers/observers before boot binds imports
    .loaded = Loaded, // image in memory, before its entry point runs
    .window = crackdown::SettingsWindow,
    .message = crackdown::SettingsMessage,
    .ui = crackdown::UpdatePcInterface,
    .pad = crackdown::KeyboardPad,        // keyboard merged with the configured controller
    .rumble = crackdown::ConfigureRumble,
    .compiler_colours = {},               // first start compiler window, 0xFFRRGGBB as the F10 menu; 0 the default
    .data_dir = [](const std::filesystem::path& portable, std::filesystem::path& selected, std::string& error) {
        // An empty or oversized override is an invalid pair, never a request
        // to resume normal discovery or install the online socket handlers.
        auto address = [](const char* key, char (&value)[16]) {
#ifdef _WIN32
            SetLastError(ERROR_SUCCESS);
            const DWORD n = GetEnvironmentVariableA(key, value, sizeof(value));
            if (!n && GetLastError() == ERROR_ENVVAR_NOT_FOUND) return false;
            if (!n || n >= sizeof(value)) value[0] = 0;
#else
            const auto* address = std::getenv(key);
            if (!address) return false;
            if (std::strlen(address) >= sizeof(value)) value[0] = 0;
            else std::strcpy(value, address);
#endif
            return true;
        };
        char local[16]{}, peer[16]{};
        const bool has_local = address("XEX_SYSTEM_LINK_LOCAL", local);
        const bool has_peer = address("XEX_SYSTEM_LINK_PEER", peer);
        const bool paired = has_local || has_peer;
        if (paired && !xam::ConfigureSystemLink(local, peer, error)) return false;
        if (!crackdown::SelectPcSaveDirectory(portable, selected, error)) return false;
        if (!paired) {
            crackdown::InitGuide(selected);
            // Native readback uses the Guide's XamEnumerate adapter.
            crackdown::InitializeAchievementMenu();
        }
        return true;
    },
    .input_captured = crackdown::PcSettingsInputCaptured,
    .frame_limit = crackdown::LimitFrameRate,
    .texture_readback = crackdown::TextureReadback,
    .reuse_tiled_vertices = true,
    .preload_files = {
        "game:/ScreenRenderer/RTWUberShader.bin", "game:/boundshaders.bsh", "game:/vfx_shaders.spk",
        "game:/crowd/crowdConcat.ccf", "game:/CameraData/transformcamera.tcam", "game:/VFX/InteriorLightZone.dat",
        "game:/VFX/ClutterGeometry.dat", "game:/vfx_textures.tpk", "game:/global.dff", "game:/Streaming/global.resblock",
        "game:/fullcity.dff", "game:/Streaming/fullcity.resblock", "game:/SpeedTree/speedtree.bnd",
        "game:/fullcity_0100_EnvironmentBlocks.dff", "game:/Streaming/fullcity_0100_EnvironmentBlocks.resblock",
        "game:/Audio/SoundDetails.dat", "game:/Audio/Generic.xwb", "game:/Audio/Materials.xwb",
        "game:/Audio/V_Generic.xwb", "game:/Audio/Vocals.dat", "game:/Audio/VoiceSounds.apk",
    },
    .prepare_worker_uploads = true,
    // Captured city passes. Xenos depth formats 22 and 23 both resolve to R32_FLOAT.
    .prewarm_resolve_formats = {{6, true}, {23, true}, {31, false}, {32, false}},
    .prewarm_shader_archives = VisitArchivedShaders,
    .seed_shader_variants = [](gpu::VariantWarmup& recipes) {
        if (crackdown::tu6) crackdown::SeedCityShaders(recipes);
    },
    .shared_depth_normal = SharedDepthNormal,
    .world_layout = &kWorld,
#ifdef _WIN32
    // DXIL keys of the two city materials in both archived daylight captures.
    .packed_vertex_key = [](uint64_t key) { return key == 0x9DA7F3E0FFBFC0C1ull || key == 0xFC6F6CD51D65B01Cull; },
    .outside_rigid_tile = OutsideRigidTile,
#endif
    .force_depth_write = crackdown::GarageSignDepth,
    .vertex_capture = crackdown::SelectParticleCapture,
    .native_strip16 = true,
    .shadow_resolution = crackdown::ShadowResolution,
    .shadow_map_side = crackdown::ShadowMapSide,
    .native_color_target = crackdown::NativeColorTarget,
    .zero_depth_alias = crackdown::LocalLightDepthClear,
    .hd_ui = [] { return crackdown::active_hd_ui.load(std::memory_order_relaxed); },
    .ui_pair = crackdown::UiPair,
    .ui_shader = crackdown::ReconstructUi,
    .ui_candidate = crackdown::HdCandidate,
    .ui_texture = crackdown::HdAsset,
    .shutdown = [] {
        crackdown::ShutdownGuide();
        crackdown::ShutdownCoopCache();
    },
    .defer_texture_hash = [](const xenos::TextureFetch& t) { return MoviePlane(t) || xenos::VirtualTexture(t); },
    .draw_placement = crackdown::DrawPlacement,
    // Allow the game thread to resume on the spare core shared by city, crowd and audio jobs.
    .shared_worker_processors = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3),
};

