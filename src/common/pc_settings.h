#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace crackdown {
inline std::atomic<bool> guide_open{false};
// The slider occupies the painted face of pcRow2, a 420 × 35 native control.
inline constexpr int kFovMin = 75, kFovStep = 5, kFovSteps = 10;
inline constexpr float kFovTrackStart = 36, kFovTrackWidth = 292;
inline std::atomic<uint32_t> visible_fov_percent{0};
enum class PcOptionCommand { Category, Row0, Row1, Row2, Row3, Previous, Next, Apply, Reset, Defaults };
struct PcOptionControl {
    std::string text;
    bool enabled = true;
    bool operator==(const PcOptionControl&) const = default;
};
struct PcOptionsSnapshot {
    uint64_t revision = 0;
    uint64_t session = 0;
    int category = -1;
    bool active = false;
    uint32_t fov_percent = 0;
    std::array<PcOptionControl, 9> controls;
    std::array<PcOptionControl, 29> input_rows;
    std::string status;
};
// Native XUI callbacks enqueue values only. The host frame owns settings and recovery.
uint64_t OpenPcSettings(int category);
void ClosePcSettings(int category = -1);
void QueuePcOption(PcOptionCommand command);
void QueuePcFov(int tick, bool relative = false);
void QueuePcControlRow(int row);
PcOptionsSnapshot ReadPcOptions();
bool PcSettingsInputCaptured();
void UpdatePcSettings();
bool PcSettingsMessage(void* window, uint32_t message, uintptr_t key, intptr_t flags, intptr_t* result);
extern bool gShowFps;
}
