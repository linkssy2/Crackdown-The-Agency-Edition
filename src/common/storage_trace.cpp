#include "storage_trace.h"
#include "kernel/kernel.h"

#include <array>
#include <atomic>
#include <cctype>
#include <mutex>
#include <set>
#include <string>
#include <utility>

namespace crackdown {
namespace {
enum class Kind { CreateFile, OpenFile, File, Close, Content };
struct Hook {
    kernel::Library library;
    uint32_t ordinal;
    const char* name;
    unsigned count;
    int iosb;
    Kind kind;
    kernel::ExportFn original = nullptr;
};
using kernel::Library;
Hook hooks[] = {
    {Library::Kernel, 0xD2, "CreateFile", 9, 3, Kind::CreateFile},
    {Library::Kernel, 0xDF, "OpenFile", 6, 3, Kind::OpenFile},
    {Library::Kernel, 0xF0, "ReadFile", 8, 4, Kind::File},
    {Library::Kernel, 0xFF, "WriteFile", 8, 4, Kind::File},
    {Library::Kernel, 0x100, "WriteGather", 8, 4, Kind::File},
    {Library::Kernel, 0xF7, "SetInfo", 5, 1, Kind::File},
    {Library::Kernel, 0xE8, "QueryInfo", 5, 1, Kind::File},
    {Library::Kernel, 0xDB, "FlushFile", 2, 1, Kind::File},
    {Library::Kernel, 0xCF, "CloseFile", 1, -1, Kind::Close},
    {Library::Xam, 0x258, "CreateContent", 7, -1, Kind::Content},
    {Library::Xam, 0x259, "CreateContentEx", 9, -1, Kind::Content},
    {Library::Xam, 0x25A, "CloseContent", 2, -1, Kind::Content},
    {Library::Xam, 0x2CB, "DeviceSelector", 6, -1, Kind::Content},
    {Library::Kernel, 0xEF, "QueryVolume", 5, 1, Kind::File},
};
std::mutex mutex;
std::set<uint32_t> save_handles;
std::atomic<unsigned> lines{0};

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}

template <size_t Index>
void Observe(PPCContext& ctx, uint8_t* base) {
    Hook& hook = hooks[Index];
    const kernel::Args args{ctx};
    std::array<uint32_t, 9> a{};
    for (unsigned i = 0; i < hook.count; ++i) a[i] = args[i];
    const uint32_t caller = uint32_t(ctx.lr);
    bool opening = hook.kind == Kind::CreateFile || hook.kind == Kind::OpenFile;
    bool trace = hook.kind == Kind::Content;
    std::string name;
    if (opening && Readable(a[2], 8)) {
        uint32_t str = kernel::R32(a[2] + 4);
        if (Readable(str, 8)) name = kernel::ReadAnsiString(str);
        std::string upper = name;
        for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
        trace = upper.find(".SAV") != std::string::npos;
    } else if (!trace) {
        std::lock_guard lock(mutex);
        trace = save_handles.contains(a[0]);
    }
    hook.original(ctx, base);
    const uint32_t status = uint32_t(ctx.r[3]);
    uint32_t handle = a[0];
    if (trace && opening && int32_t(status) >= 0 && Readable(a[0], 4)) {
        handle = kernel::R32(a[0]);
        std::lock_guard lock(mutex);
        save_handles.insert(handle);
    }
    if (hook.kind == Kind::Close && status == 0) {
        std::lock_guard lock(mutex);
        save_handles.erase(a[0]);
    }
    if (!trace || lines.fetch_add(1) >= 128) return;
    uint32_t io = hook.iosb >= 0 ? a[hook.iosb] : 0;
    LOGR("storage4802: %s lr=%08X result=%08X handle=%08X iosb=%08X/%08X "
         "args=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X name=%s",
         hook.name, caller, status, handle, Readable(io, 8) ? kernel::R32(io) : 0,
         Readable(io, 8) ? kernel::R32(io + 4) : 0,
         a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], name.c_str());
    if (hook.kind == Kind::Content) {
        const unsigned overlap_arg = Index == 9 ? 6 : Index == 10 ? 8 : Index == 11 ? 1 : 5;
        uint32_t overlap = a[overlap_arg];
        if (Readable(overlap, 0x1C))
            LOGR("storage4802: overlap=%08X status=%08X length=%08X event=%08X routine=%08X context=%08X error=%08X",
                 overlap, kernel::R32(overlap), kernel::R32(overlap + 4), kernel::R32(overlap + 0xC),
                 kernel::R32(overlap + 0x10), kernel::R32(overlap + 0x14), kernel::R32(overlap + 0x18));
    }
}

template <size_t... Indices>
void Install(std::index_sequence<Indices...>) {
    (kernel::RegisterExport(hooks[Indices].library, hooks[Indices].ordinal, Observe<Indices>), ...);
}
}  // namespace

void InitializeStorageTrace() {
    if (hooks[0].original) return;
    for (auto& hook : hooks) {
        hook.original = kernel::FindExport(hook.library, hook.ordinal);
        if (!hook.original) {
            LOGE("storage4802: cannot observe %s", hook.name);
            return;
        }
    }
    Install(std::make_index_sequence<std::size(hooks)>{});
}
}  // namespace crackdown
