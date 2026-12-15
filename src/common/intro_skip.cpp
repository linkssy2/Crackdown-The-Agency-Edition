#include "intro_skip.h"
#include "kernel/kernel.h"

#include <array>
#include <atomic>
#include <cstdlib>
#include <string_view>

namespace crackdown {
bool gSavedSkipIntro = true;
bool gSkipIntro = true;

namespace {
kernel::ExportFn original_create = nullptr;
std::atomic<unsigned> reported{0};

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}

// Only absolute paths on the title's disc aliases. A same-named file in another
// folder, a relative handle open, and every other Bink movie keep normal I/O.
unsigned BootLogo(uint32_t attributes) {
    if (!Readable(attributes, 12)) return 0;
    const uint32_t root = kernel::R32(attributes);
    if (root && root != 0xFFFFFFFD) return 0; // native CreateFileA's DOS-device root
    const uint32_t name = kernel::R32(attributes + 4);
    if (!Readable(name, 8)) return 0;
    const uint16_t length = kernel::R16(name);
    std::array<char, 96> text{};
    if (!length || length > text.size() || length > kernel::R16(name + 2)) return 0;
    const uint32_t buffer = kernel::R32(name + 4);
    if (!Readable(buffer, length)) return 0;
    for (size_t i = 0; i < length; ++i) {
        char c = char(kernel::R8(buffer + uint32_t(i)));
        if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
        text[i] = c == '/' ? '\\' : c;
    }
    std::string_view path(text.data(), length);
    if (path.starts_with("\\??\\")) path.remove_prefix(4);
    if (path.starts_with("game:")) path.remove_prefix(5);
    else if (path.starts_with("d:")) path.remove_prefix(2);
    else return 0;
    if (path == "\\xuifrontend\\msgs.bik") return 1;
    if (path == "\\xuifrontend\\rtw_logo.bik") return 2;
    return 0;
}

void CreateFile(PPCContext& ctx, uint8_t* base) {
    const kernel::Args args{ctx};
    // Existing read opens only; never interfere with creation, deletion or writes.
    constexpr uint32_t writes = 0x520D0116; // GENERIC_WRITE/ALL, MAXIMUM_ALLOWED, DELETE/DAC/OWNER, file write rights
    const uint32_t access = args[1];
    const uint32_t iosb = args[3];
    const uint32_t stack = uint32_t(ctx.r[1]);
    // The ninth argument lives in guest stack memory. Inspect it only after
    // proving the complete slot readable; malformed requests stay with the kernel.
    const unsigned logo = gSkipIntro && args[7] == 1 && (access & 0x80000001) && !(access & writes) &&
                          Readable(args[0], 4) && (!iosb || Readable(iosb, 8)) && stack &&
                          stack <= UINT32_MAX - kernel::kFirstStackArg && Readable(stack + kernel::kFirstStackArg, 4) &&
                          !(args[8] & 0x1000) ? BootLogo(args[2]) : 0; // FILE_DELETE_ON_CLOSE
    if (!logo) {
        original_create(ctx, base);
        return;
    }
    // Match kernel::OpenOnDisc's missing-existing-file result. The native
    // CreateFileA caller maps NTSTATUS to LastError and INVALID_HANDLE_VALUE.
    // In particular, the output handle is untouched on this failure.
    if (iosb) {
        kernel::W32(iosb, kernel::kObjectNameNotFound);
        kernel::W32(iosb + 4, 5); // FILE_DOES_NOT_EXIST
    }
    ctx.r[3] = kernel::kObjectNameNotFound;
    if (!(reported.fetch_or(logo, std::memory_order_relaxed) & logo))
        LOGR("intro: skipped boot logo %s", logo == 1 ? "MSGS.bik" : "RTW_Logo.bik");
}
} // namespace

void InitializeIntroSkip() {
    if (original_create) return;
    // Apply the launcher choice for this process without writing it back to settings.toml.
#ifdef _WIN32
    char choice[2]{};
    size_t length = 0;
    const bool valid = !getenv_s(&length, choice, sizeof(choice), "XEX_SKIP_INTRO") && length == 2;
#else
    const char* choice = std::getenv("XEX_SKIP_INTRO");
    const bool valid = choice && choice[0] && !choice[1];
#endif
    gSkipIntro = gSavedSkipIntro;
    if (valid && (*choice == '0' || *choice == '1')) gSkipIntro = *choice == '1';
    original_create = kernel::FindExport(kernel::Library::Kernel, 0xD2);
    if (!original_create) {
        LOGE("intro: NtCreateFile unavailable; retaining original videos");
        return;
    }
    kernel::RegisterExport(kernel::Library::Kernel, 0xD2, CreateFile);
    LOGR("intro: skip_intro=%u (startup only)", unsigned(gSkipIntro));
}
} // namespace crackdown
