#include "../common/city_detail.h"
#include "building_slots.h"
#include "distant_layout.h"
#include "app/app.h"
#include "core/diag.h"
#include "kernel/crypto.h"
#include "kernel/memory.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <new>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#endif

// Same bundled decoder as the Guide. Only the bounded zlib API is needed here.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_ZLIB
#define STBI_SUPPORT_ZLIB
#include "../../third_party/rexliveless/third_party/stb/stb_image.h"

using crackdown::ImageValue;

namespace {
// Store the installer's unmodified output, never a relocated mesh or a guest
// pointer. The 503 detail and 35 skyline blocks together fit this host budget.
constexpr size_t kLimit = size_t(1300) << 20;
constexpr uint32_t kMaxBlock = 5611520;
constexpr uint32_t kRawSize = 1028202496;
struct Block {
    uint32_t adler, packed, size;
    std::unique_ptr<uint8_t[]> bytes;
};
struct BuildingCache {
    std::mutex lock;
    Block entries[503 + 35]{};
    unsigned count{}, hits{};
    size_t used{};

    const uint8_t* Find(uint32_t adler, uint32_t packed, uint32_t size, const uint8_t* source) const {
        for (unsigned i = 0; i < count; ++i) {
            const auto& e = entries[i];
            if (e.adler == adler && e.packed == packed && e.size == size &&
                std::memcmp(e.bytes.get(), source, packed) == 0)
                return e.bytes.get() + packed;
        }
        return nullptr;
    }
};

BuildingCache& CityCache() {
    static BuildingCache cache;
    return cache;
}

// stb checks the output bound, but not the zlib trailer. Check both the
// decompressed data and the big-endian Adler value stored in the archive.
uint32_t Adler(const uint8_t* data, uint32_t size) {
    uint32_t a = 1, b = 0;
    while (size) {
        const uint32_t chunk = std::min(size, 5552u); // maximum before b can overflow
        for (uint32_t i = 0; i < chunk; ++i) {
            a += *data++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
        size -= chunk;
    }
    return (b << 16) | a;
}

bool Inflate(const uint8_t* src, uint32_t packed, uint8_t* dst, uint32_t size) {
    return stbi_zlib_decode_buffer(reinterpret_cast<char*>(dst), int(size),
                                   reinterpret_cast<const char*>(src), int(packed)) == int(size) &&
           Adler(dst, size) == ppc_ld32(src + packed - 4);
}

// The DFF directory is little endian, unlike the guest records. Limit this
// optimization to the verified retail pair before passing any data to stb.
bool ReadGeometry(BuildingCache& ready) {
    constexpr uint32_t directorySize = 46629272, archiveSize = 448243712;
    std::vector<uint8_t> archive, directory(directorySize);
    if (!kernel::ReadGameFile("game:/fullcity_0100_EnvironmentBlocks.dff", archive, 20583376) ||
        archive.size() != 20583376 || app::Sha1(archive) != "f061cfe25c9cefefc300c1186457928dbd9a7652" ||
        !Inflate(archive.data(), uint32_t(archive.size()), directory.data(), directorySize) ||
        !kernel::ReadGameFile("game:/Streaming/fullcity_0100_EnvironmentBlocks.resblock", archive, archiveSize) ||
        archive.size() != archiveSize || app::Sha1(archive) != "daf4346b1bd075dbda6c0aca4cb0f7928814c744")
        return false;
    auto le = [](const uint8_t* p) {
        uint32_t value;
        std::memcpy(&value, p, sizeof(value));
        return value;
    };
    if (le(directory.data() + 250) != 1041) return false;
    uint32_t detailed = 0, skyline = 0;
    size_t total = 0;
    for (unsigned i = 0; i < 1041; ++i) {
        const auto row = directory.data() + 254 + i * 344;
        const auto pool = row + 256;
        if (!std::memcmp(pool, u"Ren_LOD1_cStaticEnvironment", sizeof(u"Ren_LOD1_cStaticEnvironment"))) ++detailed;
        else if (!std::memcmp(pool, u"Ren_LOD3_cStaticEnvironment", sizeof(u"Ren_LOD3_cStaticEnvironment"))) ++skyline;
        else continue; // physics stays on its original path
        const auto offset = le(row + 320), size = le(row + 328), aligned = le(row + 332);
        const auto packed = le(row + 336), adler = le(row + 340);
        if (le(row + 324) || offset % 2048 || !size || size > kMaxBlock || size % mem::kPage ||
            packed < 6 || packed > size || aligned != ((packed + 2047) & ~2047u) ||
            offset > archiveSize - aligned || ready.count >= std::size(ready.entries) ||
            ready.used + packed + size > kLimit) return false;
        const auto src = archive.data() + offset + aligned - packed;
        if (ppc_ld16(src) != 0x789C || ppc_ld32(src + packed - 4) != adler) return false;
        auto& e = ready.entries[ready.count++];
        e = {adler, packed, size, std::make_unique_for_overwrite<uint8_t[]>(packed + size)};
        std::memcpy(e.bytes.get(), src, packed);
        ready.used += packed + size;
        total += size;
    }
    return detailed == 503 && skyline == 35 && total == kRawSize;
}

bool ReadPrepared(BuildingCache& ready) {
    namespace fs = std::filesystem;
    const auto folder = app::StorageDir() / "cache";
    const auto path = folder / "world-v1.bin";
    std::error_code ec;
    if (!fs::is_directory(fs::symlink_status(folder, ec)) || !fs::is_regular_file(fs::symlink_status(path, ec)))
        return false;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != kRawSize) return false;
    file.seekg(0);
    // The prepared stream is nearly a GiB. Use system acceleration where
    // available, without creating a second full-size copy just to hash it.
#ifdef _WIN32
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(BCRYPT_SHA1_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0) < 0) return false;
    std::unique_ptr<void, decltype(&BCryptDestroyHash)> owned(hash, BCryptDestroyHash);
#else
    alignas(8) uint8_t hash[128];
    crypto::ShaInit(hash);
#endif
    for (auto& e : ready.entries) {
        const auto dst = e.bytes.get() + e.packed;
        if (!file.read(reinterpret_cast<char*>(dst), e.size) || Adler(dst, e.size) != e.adler) return false;
#ifdef _WIN32
        if (BCryptHashData(hash, dst, e.size, 0) < 0) return false;
#else
        crypto::ShaUpdate(hash, dst, e.size);
#endif
    }
    constexpr uint8_t expected[] = {0xaa, 0x2f, 0x6f, 0x29, 0xe4, 0xbf, 0x38, 0x54, 0x7b, 0x2f,
                                    0xf0, 0x75, 0xd5, 0x5a, 0xff, 0x6c, 0x1b, 0xb9, 0x8c, 0x82};
    uint8_t digest[20];
#ifdef _WIN32
    if (BCryptFinishHash(hash, digest, sizeof(digest), 0) < 0) return false;
#else
    crypto::ShaFinal(hash, digest);
#endif
    return !std::memcmp(digest, expected, sizeof(digest));
}

bool InflateLayoutMatches() {
    static const bool verified = crackdown::DistantLayoutMatches({
        {0x8253CE38, 0x825A6DA4, 0x3BBF011C, 0x3BDF011C},
        {0x82539A5C, 0x825A3694, 0x817E0184},
        {0x82539A64, 0x825A369C, 0x815E017C},
        {0x82539A8C, 0x825A36C4, 0x480038CD, 0x48003BC5},
        {0x82539A94, 0x825A36CC, 0x839E0188},
        {0x82539B00, 0x825A3738, 0x81610074},
        {0x8253D38C, 0x825A72BC, 0x917F0010},
        {0x8253D470, 0x825A73A0, 0x917F0014},
    });
    return verified;
}

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || (address & 3) || address > UINT32_MAX - bytes) return false;
    for (uint64_t p = address & ~(mem::kPage - 1); p < address + bytes; p += mem::kPage)
        if (!mem::IsCommitted(uint32_t(p))) return false;
    return true;
}

bool IsBuilding(const uint8_t* base, uint32_t record) {
    const auto name = base + record + 284;
    constexpr auto length = sizeof(u"Ren_LOD1_cStaticEnvironment");
    return !std::memcmp(name, base + ImageValue(0x820DB3F0, 0x820E3CC0), length) ||
           !std::memcmp(name, base + ImageValue(0x820DB428, 0x820E3CF8), length);
}

bool ValidDestination(uint32_t dest, uint32_t size) {
    if (dest % mem::kPage || !Readable(dest, size)) return false;
    if (mem::InPhysical(dest)) return mem::AllocationSize(dest - mem::kPage) >= size + mem::kPage;
    return crackdown::NativeWorldStreaming() && crackdown::WorldGeometryRange(dest, size);
}
} // namespace

void crackdown::PreloadCityBuildings() try {
    if (!NativeWorldStreaming() || !InflateLayoutMatches()) return;
    // Publish only a complete verified set before guest streaming starts.
    // A bad prepared file must leave no untrusted bytes in the live cache.
    BuildingCache ready;
    if (!ReadGeometry(ready)) {
        LOGR("Crackdown world preload skipped: unsupported archives, using on-demand streaming");
        return;
    }
    const bool prepared = ReadPrepared(ready);
    if (!prepared) {
        for (auto& e : ready.entries) {
            if (!Inflate(e.bytes.get(), e.packed, e.bytes.get() + e.packed, e.size)) {
                LOGR("Crackdown world preload failed verification, using on-demand streaming");
                return;
            }
        }
    }
    auto& cache = CityCache();
    std::lock_guard guard(cache.lock);
    if (cache.count) return;
    for (unsigned i = 0; i < ready.count; ++i) cache.entries[i] = std::move(ready.entries[i]);
    cache.count = ready.count;
    cache.used = ready.used;
    LOGR("Crackdown world preload blocks=%u prepared=%u inflated=%u host KiB=%zu", cache.count,
         prepared ? cache.count : 0, prepared ? 0 : cache.count, cache.used / 1024);
} catch (const std::exception&) {
    LOGR("Crackdown world preload unavailable, using on-demand streaming");
}

PPC_EXTERN_FUNC(__imp__sub_8253D358);
PPC_FUNC(sub_8253D358) {
    using kernel::R32;
    if (!crackdown::CityDetailExperiment() || ctx.lr != ImageValue(0x82539A90, 0x825A36C8) ||
        !base || !InflateLayoutMatches()) return __imp__sub_8253D358(ctx, base);
    const auto args = uint32_t(ctx.r[3]), record = uint32_t(ctx.r[30]), slot = uint32_t(ctx.r[26]);
    if (args != uint32_t(ctx.r[1]) + 96 || args < mem::kStackBase || args > mem::kStackEnd - 24 ||
        !Readable(args, 24) || !Readable(record, 396) || !Readable(slot, 4) || !IsBuilding(base, record))
        return __imp__sub_8253D358(ctx, base);
    const auto source = R32(args), packed = R32(args + 4), size = R32(args + 8), dest = R32(args + 12);
    const auto aligned = R32(record + 384), adler = R32(record + 392);
    if (!size || size > kMaxBlock || size % mem::kPage || packed < 6 || packed > size ||
        aligned != ((packed + 2047) & ~2047u) || size != R32(record + 380) || packed != R32(record + 388) ||
        R32(args + 16) || R32(args + 20) || dest != R32(slot) || !ValidDestination(dest, size) ||
        source != dest + size - packed || kernel::R16(source) != 0x789C || R32(dest + size - 4) != adler)
        return __imp__sub_8253D358(ctx, base);

    auto& cache = CityCache();
    const auto bytes = size + packed;
    const uint8_t* found;
    bool room;
    {
        std::lock_guard guard(cache.lock);
        found = cache.Find(adler, packed, size, base + source);
        room = cache.count < std::size(cache.entries) && cache.used + bytes <= kLimit;
        if (found && diag::Perf() && (++cache.hits == 1 || cache.hits % 32 == 0))
            LOGR("Crackdown city cache hits=%u blocks=%u host KiB=%zu", cache.hits, cache.count, cache.used / 1024);
    }
    if (found) {
        // Entries are immutable for this process. The native caller still
        // checks the result and runs its own installers in the new slot.
        mem::ScopedGuestWrite write(dest, size);
        std::memcpy(base + dest, found, size);
        ppc_st32(base + args + 20, adler);
        ctx.r[3] = 0;
        return;
    }

    // The compressed stream sits at the end of the output buffer. Save it
    // before the in-place inflate and admit only successful, verified data.
    std::unique_ptr<uint8_t[]> copy(room ? new (std::nothrow) uint8_t[bytes] : nullptr);
    if (copy) std::memcpy(copy.get(), base + source, packed);
    __imp__sub_8253D358(ctx, base);
    if (!copy || ctx.r[3] || R32(args + 16) || R32(args + 20) != adler) return;
    std::memcpy(copy.get() + packed, base + dest, size);
    std::lock_guard guard(cache.lock);
    if (cache.count == std::size(cache.entries) || cache.used + bytes > kLimit ||
        cache.Find(adler, packed, size, copy.get())) return;
    cache.entries[cache.count++] = {adler, packed, size, std::move(copy)};
    cache.used += bytes;
    if (diag::Perf() && (cache.count == 1 || cache.count % 16 == 0))
        LOGR("Crackdown city cache blocks=%u host KiB=%zu hits=%u", cache.count, cache.used / 1024, cache.hits);
}
