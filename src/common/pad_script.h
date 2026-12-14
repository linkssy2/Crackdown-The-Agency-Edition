#pragma once
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "core/input.h"

namespace crackdown {

// Explicitly armed test input only. No file I/O, sleeping or OS input injection.
class PadScript {
public:
    static constexpr size_t kMaxBytes = 8192, kMaxSteps = 64;
    static constexpr uint32_t kMaxDuration = 60000, kArmLifetime = 2000;
    enum class Event { None, Started, Completed, Cancelled };

    bool Arm(std::string_view text, uint64_t now, int port) {
        Cancel();
        if (text.empty() || text.size() > kMaxBytes || port < 0 || port > 3) return false;
        std::array<Step, kMaxSteps> next{};
        size_t count = 0;
        uint32_t duration = 0;
        bool header = false;
        while (!text.empty()) {
            const size_t end = text.find('\n');
            auto line = text.substr(0, end);
            text = end == text.npos ? std::string_view{} : text.substr(end + 1);
            line = Trim(line.substr(0, line.find('#')));
            if (line.empty()) continue;
            if (!header) {
                if (line != "XEX_PAD_SCRIPT 1") return false;
                header = true;
                continue;
            }
            std::array<int, 8> values{};
            for (int& value : values) {
                line = Trim(line);
                const size_t space = line.find_first_of(" \t\r");
                const auto token = line.substr(0, space);
                if (token.empty()) return false;
                const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
                if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size()) return false;
                line = space == line.npos ? std::string_view{} : line.substr(space);
            }
            if (!Trim(line).empty() || count == kMaxSteps || values[0] < 1 || values[0] > 10000 ||
                uint32_t(values[0]) > kMaxDuration - duration || values[1] < 0 ||
                values[1] > 0xFFFF || (values[1] & ~0xF3FF) || values[6] < 0 || values[6] > 255 ||
                values[7] < 0 || values[7] > 255) return false;
            for (size_t i = 2; i < 6; ++i) if (values[i] < -32768 || values[i] > 32767) return false;
            duration += uint32_t(values[0]);
            auto& step = next[count++];
            step.end = duration;
            step.pad = {true, uint16_t(values[1]), uint8_t(values[6]), uint8_t(values[7]),
                        int16_t(values[2]), int16_t(values[3]), int16_t(values[4]), int16_t(values[5])};
        }
        if (!header || !count) return false;
        steps_ = next; count_ = count; duration_ = duration; armed_ = now; port_ = port;
        return true;
    }

    Event Apply(uint64_t now, int port, bool consume, bool eligible, bool manual, input::Pad& pad) {
        if (!Active()) return Event::None;
        if (port != port_ || !eligible || manual || now < armed_ ||
            (!started_ && now - armed_ > kArmLifetime) || (started_ && now < began_)) {
            Cancel(); return Event::Cancelled;
        }
        if (started_ && now - began_ >= duration_) { Cancel(); return Event::Completed; }
        if (!consume) return Event::None;
        const bool starting = !started_;
        if (starting) { began_ = now; started_ = true; }
        const uint64_t elapsed = now - began_;
        size_t at = 0;
        while (at < count_ && elapsed >= steps_[at].end) ++at;
        if (at == count_) { Cancel(); return Event::Completed; }
        const bool connected = pad.connected;
        pad = steps_[at].pad;
        pad.connected |= connected;
        return starting ? Event::Started : Event::None;
    }

    bool Cancel() noexcept {
        const bool active = Active();
        count_ = 0; started_ = false; port_ = -1;
        return active;
    }
    bool Active() const noexcept { return count_ != 0; }
    size_t Steps() const noexcept { return count_; }
    uint32_t Duration() const noexcept { return duration_; }

private:
    static std::string_view Trim(std::string_view text) noexcept {
        const size_t first = text.find_first_not_of(" \t\r");
        if (first == text.npos) return {};
        return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
    }
    struct Step { uint32_t end = 0; input::Pad pad; };
    std::array<Step, kMaxSteps> steps_{};
    size_t count_ = 0;
    uint32_t duration_ = 0;
    uint64_t armed_ = 0, began_ = 0;
    int port_ = -1;
    bool started_ = false;
};
} // namespace crackdown
