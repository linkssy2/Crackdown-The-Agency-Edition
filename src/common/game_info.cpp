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
void Loaded() {
    crackdown::tu6 = kernel::LoadedImage().entry == 0x827CF278;
    crackdown::ConfigureDownloadableContent(kernel::LoadedImage().title_id, kernel::LoadedImage().entry);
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
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex with its folders beside it.",
    .images = {{"default.xex", "Crackdown"}},  // each recompiled xex and its exe, for title launches
    .options = {{"native_direct_draws", &crackdown::gNativeDirectDraws, nullptr},
                {"skip_intro", &crackdown::gSavedSkipIntro, nullptr},
                {"show_fps", &crackdown::gShowFps, nullptr},
                {"hd_ui", &crackdown::saved_quality.hd_ui, nullptr},
                {"distant_lod", nullptr, &crackdown::saved_quality.distant_lod},
                {"view_distance", nullptr, &crackdown::saved_quality.view_distance},
                {"shadow_resolution", nullptr, &crackdown::saved_quality.shadow_resolution},
                {"texture_sharpness", nullptr, &crackdown::saved_quality.texture_sharpness}},
    .load = [](const void* table) {
        crackdown::LoadInputPreferences(table);
        crackdown::ApplyGraphicsQuality(crackdown::saved_quality);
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
    .defer_texture_hash = MoviePlane,
    .draw_placement = crackdown::DrawPlacement,
};

