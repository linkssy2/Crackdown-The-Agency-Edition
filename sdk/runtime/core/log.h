#pragma once
#include "core/diag.h"
#include <cstdarg>
#include <cstdint>
#include <string>

namespace logx {

// Errors always reach stderr. Reports require an explicit diagnostic session.
enum class Level { Debug, Info, Warn, Error, Report };

// release: dir/prefix.log, carried on when append; debug: dir/prefix_NNN.log per run, newest 30 kept
void Init(const std::string& dir, const std::string& prefix, bool append = false);
void Write(Level lv, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void Flush();
const std::string& Path();

#ifdef NDEBUG
inline constexpr bool kVerbose = false;
#else
inline constexpr bool kVerbose = true;
#endif

}  // namespace logx

// Skip argument evaluation too. Some reports read guest memory or format paths.
#define LOGX_IF(condition, level, ...) \
    ((condition) ? ::logx::Write(::logx::Level::level, __VA_ARGS__) : (void)0)
#define LOGD(...) LOGX_IF(::logx::kVerbose && ::diag::Enabled(), Debug, __VA_ARGS__)
#define LOGI(...) LOGX_IF(::logx::kVerbose && ::diag::Enabled(), Info, __VA_ARGS__)
#define LOGW(...) LOGX_IF(::logx::kVerbose && ::diag::Enabled(), Warn, __VA_ARGS__)
#define LOGE(...) ::logx::Write(::logx::Level::Error, __VA_ARGS__)
#define LOGR(...) LOGX_IF(::diag::Enabled(), Report, __VA_ARGS__)
