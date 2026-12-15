#include "../common/title_update.h"
#include "free_aim.h"
#include "free_aim_parts.h"
#include "cpu/ppc_context.h"
#include "kernel/memory.h"
#include "core/log.h"

using crackdown::ImageValue;

#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace free_aim_hud {
struct Sample { uint32_t target = 0, clock = 0, frame = 0; };
std::mutex sample_mutex;
Sample sample;

bool Readable(uint32_t address, uint32_t bytes) {
    if (!address || address > UINT32_MAX - bytes) return false;
    for (uint64_t at = address; at < uint64_t(address) + bytes; at = (at & ~uint64_t(4095)) + 4096)
        if (!mem::IsCommitted(uint32_t(at))) return false;
    return true;
}
uint32_t Word(const uint8_t* base, uint32_t address) {
    const auto* p = base + address;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
bool Frame(const uint8_t* base, Sample& value) {
    if (!base || !Readable(ImageValue(0x82DE25C0, 0x82E79A14), 4)) return false;
    value.clock = Word(base, ImageValue(0x82DE25C0, 0x82E79A14));
    if ((value.clock & 3) || !Readable(value.clock, 0x14)) return false;
    value.frame = Word(base, value.clock + 0x10);
    return true;
}
uint32_t Target(const uint8_t* base) {
    if (!base || !Readable(ImageValue(0x82DE3F3C, 0x82E7B3DC), 4)) return 0;
    const uint32_t player = Word(base, ImageValue(0x82DE3F3C, 0x82E7B3DC));
    if ((player & 3) || !Readable(player, 0x128)) return 0;
    const uint32_t component = Word(base, player + 0x124);
    if (component < 0x20 || (component & 3)) return 0;
    const uint32_t character = component - 0x20;
    if (!Readable(character, ImageValue(0x1424, 0xC78))) return 0;
    return Word(base, character + ImageValue(0x1420, 0xC74));
}
void Select(PPCContext& ctx, const uint8_t* base) {
    const uint32_t target = Target(base);
    if (!free_aim::Target(base, target)) return;
    Sample now{target}, seen;
    { std::lock_guard lock(sample_mutex); seen = sample; }
    uint32_t entity = 0;
    if (Frame(base, now) && seen.target == now.target && seen.clock == now.clock && seen.frame == now.frame &&
        Readable(target, ImageValue(0x4C0, 0x4D0))) {
        // Native8257784C retains this direct ray hit before the cone search replaces its temporary.
        // Read the managed reference each time: native destruction/reset may have cleared it.
        const uint32_t reference = Word(base, target + ImageValue(0x4BC, 0x4CC));
        if (reference > 0x20 && !(reference & 3) && Readable(reference - 0x20, 0x19C)) {
            const uint32_t table = Word(base, reference - 0x20);
            if (!(table & 3) && Readable(table, 0x1C8)) entity = reference - 0x20;
        }
    }
    ctx.r[3] = entity;
}

// These two fixed native frames are verified in verify_free_aim_hud.py;
// this is not a general stack walk. Read the fresh result before the camera helper
// discards the collision metadata, including movement over the same entity.
struct HitTrace {
    uint32_t target{}, entity{}, table{}, body{}, shape{}, shape_table{}, key{}, flags{};
    uint32_t method{}, descriptors{}, count{};
    std::array<float, 3> start{}, end{}, hit{}, normal{};
    std::array<int32_t, 3> cell{};
};
bool ReadHitTrace(const PPCContext& ctx, const uint8_t* base, HitTrace& out) {
    const uint32_t sp = uint32_t(ctx.r[1]);
    if (!base || (sp & 15) || !Readable(sp, 0x210) ||
        Word(base, sp + 0xE8) != ImageValue(0x825767F8, 0x825E1190) ||
        Word(base, sp + 0x208) != ImageValue(0x825776B8, 0x825E2070) ||
        uint32_t(ctx.r[31]) != sp + 0x180) return false;
    out.target = Word(base, sp + 0xDC); // camera helper r30 saved by raycast's savegpr29
    if (out.target != Target(base) || !free_aim::Target(base, out.target)) return false;
    if (!uint8_t(ctx.r[3])) return true; // the native miss path initializes no shape key/normal
    out.entity = Word(base, sp + 0x180);
    out.body = Word(base, sp + 0xC0);
    out.key = Word(base, sp + 0xB0);
    const float fraction = std::bit_cast<float>(Word(base, sp + 0xB4));
    if (!std::isfinite(fraction) || fraction < 0 || fraction > 1) return false;
    for (unsigned i = 0; i < 3; ++i) {
        out.start[i] = std::bit_cast<float>(Word(base, sp + 0x70 + 4 * i));
        out.end[i] = std::bit_cast<float>(Word(base, sp + 0x80 + 4 * i));
    }
    out.hit = free_aim_parts::Hit(out.start, out.end, fraction);
    for (unsigned i = 0; i < 3; ++i) {
        out.normal[i] = std::bit_cast<float>(Word(base, sp + 0xA0 + 4 * i));
        if (!std::isfinite(out.hit[i]) || std::abs(out.hit[i]) > 1000000.f) return false;
        out.cell[i] = int32_t(std::floor(out.hit[i] * 16));
    }
    if (!(out.body & 3) && Readable(out.body, 0x1C)) {
        out.shape = Word(base, out.body);
        out.flags = base[out.body + 0x18];
        if (!(out.shape & 3) && Readable(out.shape, 4)) out.shape_table = Word(base, out.shape);
    }
    if ((out.entity & 3) || !Readable(out.entity, 4)) return true;
    out.table = Word(base, out.entity);
    if ((out.table & 3) || !Readable(out.table, 0x1C0)) return true;
    out.method = Word(base, out.table + 0x1A8);
    if (out.method == ImageValue(0x822A1E18, 0x822CAB80) && Readable(out.entity, ImageValue(0x1428, 0xC7C))) {
        const uint32_t data = Word(base, out.entity + ImageValue(0x1424, 0xC78));
        if (!(data & 3) && Readable(data, 0xD0)) { out.descriptors = data + 0x10; out.count = 6; }
    } else if (out.method == ImageValue(0x824C4470, 0x82517608) && Readable(out.entity, 0x19A0)) {
        const uint32_t count = base[out.entity + 0x1990];
        if (count <= 32 && Readable(out.entity + 0x19A0, count * 0x20)) {
            out.descriptors = out.entity + 0x19A0; out.count = count;
        }
    }
    return true;
}
bool SameHit(const HitTrace& a, const HitTrace& b) {
    return a.target == b.target && a.entity == b.entity && a.table == b.table &&
           a.body == b.body && a.shape == b.shape && a.key == b.key && a.cell == b.cell;
}

float Float(const uint8_t* base, uint32_t address) { return std::bit_cast<float>(Word(base, address)); }
bool Point(const uint8_t* base, uint32_t address, free_aim_parts::Point& value) {
    if (!Readable(address, 12)) return false;
    for (unsigned i = 0; i < 3; ++i) {
        value[i] = Float(base, address + i * 4);
        if (!std::isfinite(value[i])) return false;
    }
    return true;
}

// Added native queries use an isolated context and restore their entire private
// stack area. They never call the damage handlers or the target-selection tail.
struct Queries {
    PPCContext context;
    uint8_t* base;
    uint32_t begin = 0, end = 0;
    std::array<uint8_t, 0x1000> saved{};
    Queries(const PPCContext& caller, uint8_t* memory) : context(caller), base(memory) {
        const uint32_t sp = uint32_t(caller.r[1]);
        if ((sp & 15) || sp < saved.size() || !Readable(sp - uint32_t(saved.size()), uint32_t(saved.size()))) return;
        begin = sp - uint32_t(saved.size()); end = sp;
        std::memcpy(saved.data(), base + begin, saved.size());
        context.r[1] = sp - 0x100;
    }
    ~Queries() { if (begin) std::memcpy(base + begin, saved.data(), saved.size()); }
    bool Outside(uint32_t address, uint32_t bytes) const {
        return begin && Readable(address, bytes) && (uint64_t(address) + bytes <= begin || address >= end);
    }
    bool Call(uint32_t address, uint32_t object, uint32_t argument, PPCContext& result) const {
        const uint32_t code = ImageValue(0x82130000, 0x82140000);
        const uint32_t words = ImageValue(2695549, (0x82C02DF4 - 0x82140000) / 4);
        const uint32_t slot = (address - code) >> 2;
        if (!begin || !context.table || (address & 3) || slot >= words || !context.table[slot]) return false;
        result = context; result.r[3] = object; result.r[4] = argument;
        context.table[slot](result, base);
        return true;
    }
};

struct Descriptors { uint32_t entity{}, table{}, address{}, count{}; bool actor{}; };
bool Describe(const uint8_t* base, uint32_t entity, Descriptors& result) {
    if ((entity & 3) || !Readable(entity, 4)) return false;
    const uint32_t table = Word(base, entity);
    if ((table & 3) || !Readable(table, 0x1C0) || Word(base, table + 0x150) != ImageValue(0x821E04C0, 0x821F6DD8)) return false;
    const uint32_t method = Word(base, table + 0x1A8);
    uint32_t address = 0, count = 0;
    if (method == ImageValue(0x822A1E18, 0x822CAB80) && Word(base, table + 0x1AC) == ImageValue(0x82371B00, 0x82431D20) && Readable(entity, ImageValue(0x1428, 0xC7C))) {
        const uint32_t data = Word(base, entity + ImageValue(0x1424, 0xC78));
        if ((data & 3) || !Readable(data, 0xD0)) return false;
        address = data + 0x10; count = 6;
    } else if (method == ImageValue(0x824C4470, 0x82517608) && Word(base, table + 0x1AC) == ImageValue(0x824C44E0, 0x82517678) && Readable(entity, 0x19A0)) {
        count = base[entity + 0x1990]; address = entity + 0x19A0;
        if (!count || count > 32 || !Readable(address, count * 0x20)) return false;
    } else return false;
    result = {entity, table, address, count, method == ImageValue(0x822A1E18, 0x822CAB80)};
    return true;
}
bool WorldDescriptor(const uint8_t* base, uint32_t at, free_aim_parts::Descriptor& result) {
    free_aim_parts::Point local;
    if (!Readable(at, 0x20) || !Point(base, at, local)) return false;
    const uint32_t owner = Word(base, at + 0x10);
    result.type = base[at + 0x14];
    if (result.type > 6) return false;
    if (!owner) { result.world = local; return true; }
    if ((owner & 3) || !Readable(owner, 0x150)) return false;
    const uint32_t table = Word(base, owner);
    if ((table & 3) || !Readable(table, 0x154) || Word(base, table + 0x150) != ImageValue(0x821E04C0, 0x821F6DD8)) return false;
    free_aim_parts::Matrix matrix;
    for (unsigned row = 0; row < 4; ++row)
        for (unsigned col = 0; col < 4; ++col) matrix[row][col] = Float(base, owner + 0x110 + row * 16 + col * 4);
    result.world = free_aim_parts::World(local, matrix);
    for (float v : result.world) if (!std::isfinite(v)) return false;
    return true;
}
int ActorPart(Queries& query, const Descriptors& set, const free_aim_parts::Point& hit) {
    auto* base = query.base;
    if (!query.Outside(set.entity, ImageValue(0x19AC, 0x11DC)) || !query.Outside(set.table, ImageValue(0x44C, 0x450)) ||
        Word(base, set.table + 0xC4) != ImageValue(0x821E0510, 0x821F6DE8) || Word(base, set.table + 0x198) != ImageValue(0x822982C8, 0x822C0810) ||
        Word(base, set.table + 0x19C) != ImageValue(0x82298380, 0x822C0888) || Word(base, set.table + ImageValue(0x448, 0x44C)) != ImageValue(0x822989B8, 0x822C0F18) ||
        Word(base, set.entity + ImageValue(0x1534, 0xD7C)) != set.entity || !Readable(ImageValue(0x82DE23D4, 0x82E7981C), 4)) return -1;
    const uint32_t bones = Word(base, set.entity + ImageValue(0x19A8, 0x11D8)), layout = Word(base, ImageValue(0x82DE23D4, 0x82E7981C));
    if ((bones & 15) || (layout & 3) || !query.Outside(layout, 0x124)) return -1;
    // TU6 adds a second virtual call in each bounds getter. Admit only
    // the pedestrian and player getter pairs, including the flag byte they read.
    if (crackdown::tu6) {
        const auto bounds = Word(base, set.entity + 0x4EC);
        if ((bounds & 3) || !query.Outside(bounds, 4)) return -1;
        const auto table = Word(base, bounds);
        if ((table & 3) || !query.Outside(table, 0x3C)) return -1;
        const auto lower = Word(base, table + 0x30), upper = Word(base, table + 0x38);
        if (!((lower == 0x822DE7B8 && upper == 0x822DE7F0 && query.Outside(bounds, 0x252)) ||
              (lower == 0x822D42E8 && upper == 0x822D4320 && query.Outside(bounds, 0x283)))) return -1;
    }
    // 82298718 maps six logical bones to 64-byte skeleton matrices. Validate
    // every native read before invoking the unchanged world-bone classifier.
    for (uint32_t offset : {0x110u, 0x108u, 0x114u, 0x118u, 0x11Cu, 0x120u}) {
        const uint64_t matrix = uint64_t(bones) + uint64_t(Word(base, layout + offset)) * 64;
        if (matrix > UINT32_MAX || !query.Outside(uint32_t(matrix), 64)) return -1;
        free_aim_parts::Point translation;
        if (!Point(base, uint32_t(matrix) + 0x30, translation)) return -1;
    }
    const uint32_t point = query.end - 0x40;
    for (unsigned i = 0; i < 3; ++i) ppc_stf32(base + point + i * 4, hit[i]);
    ppc_stf32(base + point + 12, 1.f);
    PPCContext result;
    if (!query.Call(ImageValue(0x822DBF08, 0x8230CAF0), set.entity + ImageValue(0x1430, 0xC80), point, result)) return -1;
    return free_aim_parts::Actor(uint32_t(result.r[3]));
}
// Exact native RTTI query template. Derived firearms use the same read-only
// body with a different class-global address; unsupported bodies fail closed.
bool Firearm(const uint8_t* base, uint32_t weapon) {
    if ((weapon & 3) || !Readable(weapon, 0x9C)) return false;
    const uint32_t table = Word(base, weapon + 0x34);
    if ((table & 3) || !Readable(table, 8)) return false;
    const uint32_t query = Word(base, table + 4);
    const uint32_t body[] = {
        0x3D608307,0x81240000,0x814BBC18,0x816A0000,0x7F095840,0x419A004C,
        0x81640050,0x5569077E,0x7D6B1E70,0x7D6B5214,0x890B002D,ImageValue(0x3D6082BB, 0x3D6082C4),
        ImageValue(0x396BAC1C, 0x396BB44C),0x814B0004,0x816B0000,0x7D4A4830,0x7D4A4038,0x7D6A5850,
        0x7D6B0034,0x556BDFFE,0x696B0001,0x2B0B0000,0x39600000,0x419A0008,
        0x39600001,0x5563063E,0x4E800020};
    if ((query & 3) || !Readable(query, sizeof(body))) return false;
    for (unsigned i = 0; i < std::size(body); ++i) {
        const uint32_t mask = i == 0 || i == 2 ? 0xFFFF0000u : UINT32_MAX;
        if ((Word(base, query + i * 4) & mask) != (body[i] & mask)) return false;
    }
    const uint32_t slot = ((Word(base, query) & 0xFFFF) << 16) + int16_t(Word(base, query + 8));
    if (!Readable(slot, 4) || !Readable(ImageValue(0x8306BC18, 0x83090AE8), 4)) return false;
    const uint32_t actual = Word(base, slot), wanted = Word(base, ImageValue(0x8306BC18, 0x83090AE8));
    if ((actual & 3) || (wanted & 3) || !Readable(actual, 4) || !Readable(wanted, 0x54)) return false;
    if (Word(base, actual) == Word(base, wanted)) return true;
    const uint32_t index = Word(base, wanted + 0x50);
    const int64_t address = int64_t(actual) + (int32_t(index) >> 3) + 0x2D;
    if (address <= 0 || address >= UINT32_MAX || !Readable(uint32_t(address), 1) || !Readable(ImageValue(0x82BAAC1C, 0x82C3B44C), 8)) return false;
    const uint32_t bit = Word(base, ImageValue(0x82BAAC20, 0x82C3B450)) << (index & 7);
    return Word(base, ImageValue(0x82BAAC1C, 0x82C3B44C)) - (bit & base[uint32_t(address)]) != 0;
}

uint32_t Weapon(const uint8_t* base, uint32_t target) {
    if (!Readable(target, 8)) return 0;
    const uint32_t owner = Word(base, target + 4);
    if ((owner & 3) || !Readable(owner, ImageValue(0x18A4, 0x10D4))) return 0;
    const uint32_t weapon = Word(base, owner + ImageValue(0x18A0, 0x10D0));
    return !(weapon & 3) && Readable(weapon, 0x9C) ? weapon : 0;
}
bool Alive(const uint8_t* base, uint32_t entity) {
    if ((entity & 3) || !Readable(entity, 0x19C)) return false;
    const uint32_t table = Word(base, entity);
    if ((table & 3) || !Readable(table, 0xC8)) return false;
    const uint32_t getter = Word(base, table + 0xC4);
    // Seat references can point to the character interface. Its +C4
    // getter (8213F040) returns the active byte, not the body's health.
    if (getter == ImageValue(0x8213F040, 0x8214F5F8)) return base[entity + ImageValue(0x14C, 0x14F)] != 0;
    if (getter != ImageValue(0x821E0510, 0x821F6DE8)) return false;
    // 821E0510: exact native descriptor eligibility/occupant predicate.
    const float product = Float(base, entity + 0x198) * Float(base, entity + 0x194);
    return product == 0.f || Float(base, entity + 0x190) > 0.f;
}

bool EligiblePart(const uint8_t* base, const Descriptors& set, uint32_t selected, uint32_t weapon,
                  uint32_t display_target = 0) {
    if (selected >= set.count || selected >= 12 || !Readable(set.address, set.count * 0x20)) return false;
    // Native8257A548..560 always enables body before the weapon/part checks.
    if (!selected) return true;
    if (!Firearm(base, weapon)) return false;
    const uint8_t type = base[set.address + selected * 0x20 + 0x14];
    if (set.actor) {
        if (type < 1 || type > 3 || !Readable(set.entity, ImageValue(0x18C7, 0x10FE))) return false;
        const uint32_t properties = Word(base, weapon + 0x98);
        if ((properties & 3) || !Readable(properties, 0x314) || !Readable(ImageValue(0x82C633B0, 0x82CF6AD0), 0x40)) return false;
        const uint32_t power_object = Word(base, properties + 0x310);
        if ((power_object & 3) || !Readable(power_object, 0x30)) return false;
        const float power = Float(base, power_object + 0x2C), limit = Float(base, ImageValue(0x82C633C0, 0x82CF6AE0) + type * 4);
        if (power < limit) {
            const uint32_t table = Word(base, weapon);
            if ((table & 3) || !Readable(table, ImageValue(0x4D4, 0x4DC))) return false;
            const uint32_t getter = Word(base, table + ImageValue(0x4D0, 0x4D8));
            // Exact read-only native modifier getter, including inherited offset variants.
            if ((getter & 3) || !Readable(getter, 12) || Word(base, getter) != 0x81630098 ||
                (Word(base, getter + 4) & 0xFFFF0000) != 0xC02B0000 || Word(base, getter + 8) != 0x4E800020) return false;
            const int64_t at = int64_t(properties) + int16_t(Word(base, getter + 4));
            if (at <= 0 || at > UINT32_MAX || !Readable(uint32_t(at), 4)) return false;
            const float threshold = limit / Float(base, ImageValue(0x82C633E0, 0x82CF6B00) + type * 4);
            const float effective = power / Float(base, uint32_t(at));
            if (threshold > effective) return false;
        }
        if (type == 1) return Float(base, set.entity + 0x190) > 0.f;
        if (type == 3) return !(base[set.entity + ImageValue(0x18C6, 0x10FD)] & ImageValue(2, 8));
        // 8257A744 requires equipment for a lock on an arm. The direct mouse
        // hit already identified the limb, even on an unarmed pedestrian.
        if (display_target && (selected == 2 || selected == 3) && Readable(display_target, ImageValue(0x7AC, 0x7B8)) &&
            !Word(base, display_target + ImageValue(0x2DC, 0x2EC)) && !Word(base, display_target + ImageValue(0x7A8, 0x7B4)))
            return Float(base, set.entity + 0x190) > 0.f;
        const uint32_t ref = Word(base, set.entity + ImageValue(0x141C, 0xC70));
        if (ref < 0x20 || (ref & 3) || !Readable(ref - 0x20, 0x128)) return false;
        const uint32_t component = Word(base, ref - 0x20 + 0x124);
        if (component < 0x20 || (component & 3) || !Readable(component - 0x20, ImageValue(0x18A4, 0x10D4))) return false;
        return Word(base, component - 0x20 + ImageValue(0x15D4, 0xE0C)) || Word(base, component - 0x20 + ImageValue(0x18A0, 0x10D0));
    }
    if (type == 5) return Readable(set.entity, 0x194) && Float(base, set.entity + 0x190) > 0.f;
    if (type != 4 && type != 6) return false;
    uint32_t first = 0;
    while (first < set.count && base[set.address + first * 0x20 + 0x14] != type) ++first;
    if (first > selected) return false;
    const uint32_t index = selected - first;
    if (type == 4) {
        const uint64_t at = uint64_t(set.entity) + ImageValue(0x1244, 0x1234) + index * 4;
        return at <= UINT32_MAX && Readable(uint32_t(at), 4) && Word(base, uint32_t(at)) == 1;
    }
    if (!Readable(set.entity, ImageValue(0xC40, 0xC30))) return false;
    const uint32_t end = Word(base, set.entity + ImageValue(0xC30, 0xC20));
    const uint64_t at = uint64_t(set.entity) + ImageValue(0xC40, 0xC30) + index * 4;
    if (end < set.entity + ImageValue(0xC40, 0xC30) || at + 4 > end || at > UINT32_MAX || !Readable(uint32_t(at), 4)) return false;
    const uint32_t seat = Word(base, uint32_t(at));
    if ((seat & 3) || !Readable(seat, 0xC0)) return false;
    const uint32_t occupant = Word(base, seat + 0xBC);
    return occupant > 0x20 && !(occupant & 3) && Alive(base, occupant - 0x20);
}

struct PendingPart { Sample when; HitTrace hit; uint64_t revision{}; };
uint64_t part_revision = 0;
struct SelectedPart {
    Sample when;
    uint32_t entity{}, table{}, descriptors{}, count{}, weapon{}, index{};
    uint8_t type{};
    bool valid{}, cabin{};
};
PendingPart pending_part;
SelectedPart selected_part;
std::atomic<uint32_t> leg_sprite{};
constexpr uint32_t leg_offset = 680 + 4 * 268;
bool SameFrame(const Sample& a, const Sample& b) {
    return a.target == b.target && a.clock == b.clock && a.frame == b.frame;
}
bool ManagedHit(const uint8_t* base, uint32_t target, uint32_t entity) {
    return entity && entity <= UINT32_MAX - 0x20 && Readable(target, ImageValue(0x4C0, 0x4D0)) &&
           Word(base, target + ImageValue(0x4BC, 0x4CC)) == entity + 0x20;
}

// Same actor-to-player relationship test as EnemyTargeted (822B7570 /
// 822E4450). The earlier direct-ray event 85 is for pickupable objects.
bool Enemy(const uint8_t* base, uint32_t entity) {
    const uint32_t slot = ImageValue(0x82DE3F3C, 0x82E7B3DC);
    const uint32_t owner = ImageValue(0x141C, 0xC70);
    if (!Readable(slot, 4) || !Readable(entity, owner + 4)) return false;
    const uint32_t player = Word(base, slot);
    uint32_t actor = Word(base, entity + owner);
    if (!crackdown::tu6) {
        if (actor <= 0x20) return false;
        actor -= 0x20;
    }
    if ((player & 3) || !Readable(player, 280) || (actor & 3) || !Readable(actor, 280)) return false;
    const uint32_t local = Word(base, player + 276), team = Word(base, actor + 276);
    const uint32_t index = ImageValue(100, 104);
    if ((local & 3) || !Readable(local, index + 4) || !team || (team & 3)) return false;
    const uint64_t relation = uint64_t(team) + ImageValue(272, 288) + uint64_t(Word(base, local + index)) * 4;
    return relation <= UINT32_MAX && Readable(uint32_t(relation), 4) && Word(base, uint32_t(relation)) == UINT32_MAX;
}

void FinishLockTip(const PPCContext& ctx, uint8_t* base, uint32_t target) {
    // Require this frame's direct hit, even if the player aimed after hovering.
    const uint32_t sp = uint32_t(ctx.r[1]);
    if (!ctx.table || (sp & 15) || !Readable(sp, 0x190)) return;
    const uint32_t reference = Word(base, sp + 0x18C);
    if (reference <= 0x20 || !ManagedHit(base, target, reference - 0x20) ||
        Word(base, target + ImageValue(0x2DC, 0x2EC))) return;

    // VO profile 58 shows string 1415 on EnemyTargeted (83) and stops on TargetLock
    // (73). Use its native stop transition without broadcasting a hard lock.
    const uint32_t slot = ImageValue(0x82DE40A8, 0x82E7B560);
    if (!Readable(slot, 4)) return;
    const uint32_t manager = Word(base, slot);
    if ((manager & 3) || !Readable(manager, 112)) return;
    const uint32_t listeners = Word(base, manager + 108);
    if ((listeners & 3) || !Readable(listeners, 8)) return;
    const uint32_t vo = Word(base, listeners + 4);
    const uint32_t offset = ImageValue(19528, 20392) + 58 * 4;
    if ((vo & 3) || !Readable(vo, offset + 4) || Word(base, vo) != ImageValue(0x820D32C4, 0x820DB4A4) ||
        !base[vo + 8]) return;
    const uint32_t tip = Word(base, vo + offset);
    if ((tip & 3) || !Readable(tip, 32) || Word(base, tip) != ImageValue(0x820D33BC, 0x820DB59C) ||
        Word(base, tip + 4) >= 4 || Word(base, tip + 20) != 6) return;
    const uint32_t profile = Word(base, tip + 28);
    if ((profile & 3) || !Readable(profile, 44) || Word(base, profile + 24) != 73 ||
        Word(base, profile + 28) != 83 || Word(base, profile + 40) != 58) return;
    Descriptors hit;
    if (!Describe(base, reference - 0x20, hit) || !hit.actor || !Alive(base, hit.entity) ||
        !Enemy(base, hit.entity)) return;
    Queries call(ctx, base);
    if (!call.Outside(tip, 32) || !call.Outside(profile, 44) || !call.Outside(vo, offset + 4)) return;
    PPCContext result;
    call.Call(ImageValue(0x8258AF00, 0x825F6958), tip, 4, result);
}

void CapturePart(const PPCContext& ctx, const uint8_t* base) {
    HitTrace hit;
    if (!ReadHitTrace(ctx, base, hit)) return;
    Sample now{hit.target};
    if (!Frame(base, now)) return;
    std::lock_guard lock(sample_mutex);
    pending_part = {now, hit, ++part_revision}; // every update, including misses and same-entity movement
}
void PublishPart(const PPCContext& ctx, uint8_t* base, const Sample& now) {
    PendingPart pending;
    { std::lock_guard lock(sample_mutex); pending = pending_part; selected_part = {}; }
    if (!SameFrame(now, pending.when) || !ManagedHit(base, now.target, pending.hit.entity)) return;
    Descriptors set;
    if (!Describe(base, pending.hit.entity, set) || set.table != pending.hit.table) return;
    const uint32_t weapon = Weapon(base, now.target);
    if (!weapon) return;
    int chosen = -1;
    bool cabin = false;
    if (set.actor) {
        Queries query(ctx, base);
        if (!query.Outside(now.target, ImageValue(0x7C4, 0x7D0)) || !query.Outside(set.address, set.count * 0x20)) return;
        chosen = ActorPart(query, set, pending.hit.hit);
    } else {
        std::array<free_aim_parts::Descriptor, 32> descriptors;
        std::array<bool, 32> eligible{};
        for (uint32_t i = 0; i < set.count; ++i) {
            if (!WorldDescriptor(base, set.address + i * 0x20, descriptors[i])) return;
            // Preserve descriptor indices and exclude disabled parts and empty seats.
            eligible[i] = EligiblePart(base, set, i, weapon);
        }
        free_aim_parts::Point direction;
        double length = 0;
        for (unsigned i = 0; i < 3; ++i) {
            direction[i] = pending.hit.end[i] - pending.hit.start[i];
            length += double(direction[i]) * direction[i];
        }
        if (!std::isfinite(length) || length <= 0) return;
        const double inverse = 1.0 / std::sqrt(length);
        for (float& v : direction) v = float(v * inverse);
        const auto parts = std::span(descriptors.data(), set.count);
        chosen = int(free_aim_parts::CarIndicator(parts, pending.hit.hit, direction, std::span(eligible.data(), set.count)));
        free_aim_parts::Point up, forward;
        if (!chosen && Word(base, set.address + 0x10) == set.entity &&
            Point(base, set.entity + 0x120, up) && Point(base, set.entity + 0x130, forward))
            cabin = free_aim_parts::Cabin(parts, pending.hit.hit, up, forward);
    }
    if (chosen < 0 || !EligiblePart(base, set, uint32_t(chosen), weapon, now.target)) return;
    // A native classifier may cross a callback boundary. Recheck every identity
    // before publishing; the cache never owns an entity or dereferences it later
    // without rereading the native managed reference first.
    Sample after{now.target}; Descriptors current;
    if (!free_aim::Target(base, now.target) || !Frame(base, after) || !SameFrame(now, after) ||
        !ManagedHit(base, now.target, set.entity) || !Describe(base, set.entity, current) ||
        current.table != set.table || current.address != set.address || current.count != set.count ||
        Weapon(base, now.target) != weapon) return;
    const uint8_t type = base[set.address + uint32_t(chosen) * 0x20 + 0x14];
    std::lock_guard lock(sample_mutex);
    if (SameFrame(sample, now) && SameFrame(pending_part.when, pending.when) &&
        pending_part.revision == pending.revision)
        selected_part = {now, set.entity, set.table, set.address, set.count, weapon, uint32_t(chosen), type, true, cabin};
}
bool CurrentPart(const uint8_t* base, uint32_t target, SelectedPart& result, Descriptors& set) {
    Sample now{target};
    { std::lock_guard lock(sample_mutex); result = selected_part; }
    if (!result.valid || !Frame(base, now) || !SameFrame(now, result.when) ||
        !ManagedHit(base, target, result.entity) || Weapon(base, target) != result.weapon) return false;
    return Describe(base, result.entity, set) && set.table == result.table && set.address == result.descriptors &&
        set.count == result.count && result.index < set.count && result.index < 12 &&
        base[set.address + result.index * 0x20 + 0x14] == result.type;
}
enum class PartResult { Present, Index, Entity };
void SelectPart(PPCContext& ctx, const uint8_t* base, PartResult requested) {
    const uint32_t target = Target(base);
    if (!free_aim::Target(base, target)) return;
    SelectedPart selected;
    Descriptors set;
    if (!CurrentPart(base, target, selected, set)) { ctx.r[3] = 0; return; }
    ctx.r[3] = requested == PartResult::Present ? 1 : requested == PartResult::Index ? selected.index : selected.entity;
}

void TraceHit(const PPCContext& ctx, const uint8_t* base) {
    static const bool enabled = [] {
        const char* value = std::getenv("XEX_FREE_AIM_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    if (!enabled) return;
    HitTrace value;
    Sample now;
    if (!ReadHitTrace(ctx, base, value) || !Frame(base, now)) return;
    static std::mutex mutex;
    static HitTrace previous;
    static uint32_t previous_frame = 0;
    static unsigned emitted = 0, descriptor_sets = 0;
    static std::array<unsigned, 3> category_counts{};
    std::lock_guard lock(mutex);
    const unsigned category = value.method == ImageValue(0x822A1E18, 0x822CAB80) ? 0 : value.method == ImageValue(0x824C4470, 0x82517608) ? 1 : 2;
    if (category_counts[category] >= 32 || (emitted && SameHit(value, previous))) return;
    const bool new_entity = !emitted || value.entity != previous.entity || value.table != previous.table;
    if (!new_entity && uint32_t(now.frame - previous_frame) < 8) return;
    previous = value; previous_frame = now.frame; ++emitted; ++category_counts[category];
    LOGR("free-aim-hit frame=%u target=%08X entity=%08X vtable=%08X body=%08X shape=%08X shape_vtable=%08X key=%08X flags=%02X hit=(%.5g,%.5g,%.5g) normal=(%.5g,%.5g,%.5g) desc_method=%08X count=%u",
         now.frame, value.target, value.entity, value.table, value.body, value.shape, value.shape_table,
         value.key, value.flags, value.hit[0], value.hit[1], value.hit[2], value.normal[0], value.normal[1],
         value.normal[2], value.method, value.count);
    if (new_entity && value.count && descriptor_sets < 16) {
        ++descriptor_sets;
        for (uint32_t i = 0; i < value.count; ++i) {
            const uint32_t at = value.descriptors + i * 0x20;
            LOGR("free-aim-hit descriptor=%u type=%d owner=%08X local=(%.5g,%.5g,%.5g)", i,
                 int(int8_t(base[at + 0x14])), Word(base, at + 0x10),
                 std::bit_cast<float>(Word(base, at)), std::bit_cast<float>(Word(base, at + 4)),
                 std::bit_cast<float>(Word(base, at + 8)));
        }
        if (Readable(value.entity, 0x150)) {
            for (unsigned row = 0; row < 4; ++row) {
                const uint32_t at = value.entity + 0x110 + row * 16;
                LOGR("free-aim-hit entity_matrix=%u (%.5g,%.5g,%.5g,%.5g)", row,
                     std::bit_cast<float>(Word(base, at)), std::bit_cast<float>(Word(base, at + 4)),
                     std::bit_cast<float>(Word(base, at + 8)), std::bit_cast<float>(Word(base, at + 12)));
            }
        }
    }
    if (category_counts[category] == 32)
        LOGR("free-aim-hit category=%u diagnostic limit reached (32 samples/category, at most 16 descriptor sets)", category);
}
}  // namespace free_aim_hud

void BeginFreeAimRay(PPCContext& ctx, uint8_t*) {
    std::lock_guard lock(free_aim_hud::sample_mutex);
    if (free_aim_hud::sample.target == uint32_t(ctx.r[3])) free_aim_hud::sample = {};
    if (free_aim_hud::pending_part.when.target == uint32_t(ctx.r[3])) free_aim_hud::pending_part = {};
    if (free_aim_hud::selected_part.when.target == uint32_t(ctx.r[3])) free_aim_hud::selected_part = {};
}
void MarkFreeAimRay(PPCContext& ctx, uint8_t* base) {
    free_aim_hud::Sample now{uint32_t(ctx.r[29])};
    if (!free_aim::Target(base, now.target) || !free_aim_hud::Frame(base, now)) return;
    free_aim_hud::FinishLockTip(ctx, base, now.target);
    { std::lock_guard lock(free_aim_hud::sample_mutex); free_aim_hud::sample = now; }
    free_aim_hud::PublishPart(ctx, base, now);
}
void SelectFreeAimHud(PPCContext& ctx, uint8_t* base) { free_aim_hud::Select(ctx, base); }
void TraceFreeAimHit(PPCContext& ctx, uint8_t* base) {
    free_aim_hud::CapturePart(ctx, base);
    free_aim_hud::TraceHit(ctx, base);
}
void FreeAimPartPresent(PPCContext& ctx, uint8_t* base) {
    free_aim_hud::SelectPart(ctx, base, free_aim_hud::PartResult::Present);
}
void FreeAimPartIndex(PPCContext& ctx, uint8_t* base) {
    free_aim_hud::SelectPart(ctx, base, free_aim_hud::PartResult::Index);
}
void FreeAimPartEntity(PPCContext& ctx, uint8_t* base) {
    free_aim_hud::SelectPart(ctx, base, free_aim_hud::PartResult::Entity);
}
namespace free_aim_hud {
bool SpritePart(const uint8_t* base, uint32_t hud, bool body, SelectedPart& part, uint32_t& panel) {
    if (!base || (hud & 3) || !Readable(hud, 6215) || Word(base, hud) != ImageValue(0x820A7768, 0x820ADCF0) ||
        base[hud + 12] != 1 || base[hud + 6214] != body) return false;
    const uint32_t target = Target(base);
    panel = Word(base, hud + 40);
    Descriptors set;
    return free_aim::Target(base, target) && CurrentPart(base, target, part, set) &&
           set.actor == !body && Readable(target, ImageValue(0x7AC, 0x7B8)) && !Word(base, target + ImageValue(0x2DC, 0x2EC)) &&
           !Word(base, target + ImageValue(0x7A8, 0x7B4)) && !(panel & 3) && Readable(panel, 256) &&
           Word(base, panel + 56) == part.entity;
}
}
// Change only the sprite receiving the native pulse at 823F4448. The
// occupant health query at 823F5D98 still receives the actual body index.
void SelectFreeAimSprite(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_hud;
    const uint32_t hud = uint32_t(ctx.r[31]), slot = uint32_t(ctx.r[11]);
    leg_sprite.store(0, std::memory_order_relaxed);
    uint32_t panel;
    SelectedPart part;
    if ((slot != 1 && slot != 4) || !SpritePart(base, hud, slot == 1, part, panel)) return;
    if (slot == 1 && !part.index && !part.type && part.cabin) ctx.r[11] = 2;
    if (slot == 4 && part.type == 3 && (part.index == 4 || part.index == 5))
        leg_sprite.store(hud + leg_offset, std::memory_order_relaxed);
}

// SubTargetLeg contains both legs in one 176-wide mask, centered on x=145.
// Submit two adjacent pieces of the original quad with independent tints.
// 826B9688 copies the vertices before returning. Never edit the shared quad.
bool DrawFreeAimLegs(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_hud;
    const uint32_t sprite = uint32_t(ctx.r[30]);
    if (sprite < leg_offset || sprite != leg_sprite.load(std::memory_order_relaxed)) return false;
    const uint32_t hud = sprite - leg_offset, device = uint32_t(ctx.r[3]), vertices = uint32_t(ctx.r[6]);
    uint32_t panel;
    SelectedPart part;
    if (uint32_t(ctx.r[4]) != 6 || uint32_t(ctx.r[5]) != 4 || uint32_t(ctx.r[7]) != 24 ||
        !SpritePart(base, hud, false, part, panel) || part.type != 3 || (part.index != 4 && part.index != 5) ||
        Word(base, sprite) != ImageValue(0x820A7DC4, 0x820AE3E4) || base[sprite + 12] != 1 || Word(base, sprite + 264) ||
        !Readable(ImageValue(0x82D07F9C, 0x82D9B51C), 4) || Word(base, ImageValue(0x82D07F9C, 0x82D9B51C)) != device ||
        std::memcmp(base + sprite + 236, base + hud + 6200, 12)) return false;
    const float facing = Float(base, panel + 252);
    if (!std::isfinite(facing)) return false;
    Queries draw(ctx, base);
    if (!draw.Outside(device, 13080) || !draw.Outside(vertices, 96) || !draw.Outside(hud, 6215) ||
        !(base[device + 8] & 0x80) || std::memcmp(base + device + 5888, base + sprite + 236, 12)) return false;
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t v = vertices + i * 24;
        const float x = (i & 1) ? -.5f : .5f, y = i < 2 ? -.5f : .5f;
        if (Float(base, v) != x || Float(base, v + 16) != x || Float(base, v + 4) != y ||
            Float(base, v + 20) != y || Float(base, v + 8) != 1.f || Word(base, v + 12) != UINT32_MAX)
            return false;
    }
    const uint32_t quad = draw.end - 96;
    draw.context.r[6] = quad;
    const auto submit = [&](bool left) {
        std::memcpy(base + quad, base + vertices, 96);
        constexpr float split = 145.f / 176.f - .5f;
        for (unsigned i = left ? 0 : 1; i < 4; i += 2) {
            ppc_stf32(base + quad + i * 24, split);
            ppc_stf32(base + quad + i * 24 + 16, split);
        }
        PPCContext result;
        return draw.Call(ImageValue(0x826B9688, 0x82742A20), device, 6, result);
    };
    // Mirror sides exactly like the separate arm icons at 823F4EB4.
    const bool left = (part.index == 4) != (facing > 0.f);
    if (!submit(left)) return false;
    struct RestorePulse {
        uint8_t* color;
        const uint8_t* pulse;
        ~RestorePulse() { std::memcpy(color, pulse, 12); }
    } restore{base + device + 5888, base + sprite + 236};
    std::memcpy(base + device + 5888, base + hud + 916, 12);
    return submit(!left);
}
void RestoreFreeAimCarTint(PPCContext& ctx, uint8_t* base) {
    // 823F4790 dims parts using the native lock mask, even after 823F4448
    // highlighted the direct hit. Restore only that sprite's own pulse.
    using namespace free_aim_hud;
    const uint32_t hud = uint32_t(ctx.r[31]);
    if (!base || (hud & 3) || !Readable(hud, 6215) || Word(base, hud) != ImageValue(0x820A7768, 0x820ADCF0) ||
        base[hud + 12] != 1 || base[hud + 6214]) return; // hidden or body selected
    const uint32_t target = Target(base), panel = Word(base, hud + 40);
    SelectedPart part;
    Descriptors set;
    if (!free_aim::Target(base, target) || !CurrentPart(base, target, part, set) ||
        Word(base, target + ImageValue(0x2DC, 0x2EC)) || set.actor || !part.index || part.type < 4 || part.type > 6 ||
        (panel & 3) || !Readable(panel, 60) || Word(base, panel + 56) != part.entity ||
        !EligiblePart(base, set, part.index, part.weapon)) return;
    // 823F4E48..50 maps wheel, petrol cap and passenger to slots 4, 3 and 2.
    const uint32_t sprite = hud + 680 + (8 - part.type) * 268;
    if (Word(base, sprite) == ImageValue(0x820A7DC4, 0x820AE3E4) && base[sprite + 12] == 1 &&
        Word(base, sprite + 236) == 0x3E60E0E1)
        std::memcpy(base + sprite + 236, base + hud + 6200, 12);
}
// 823F4790 looks up a hard lock or a fallback hover after the direct hit
// has already been drawn. With no lock mask, the fallback dims the active
// part and can even re-enable a human sprite on a vehicle panel.
void PreserveFreeAimPartTint(PPCContext& ctx, uint8_t* base) {
    using namespace free_aim_hud;
    const uint32_t hover = uint32_t(ctx.r[3]), hud = uint32_t(ctx.r[24]), target = uint32_t(ctx.r[ImageValue(29, 28)]);
    if (!base || !hover || (hover & 3) || hover > UINT32_MAX - 0x20 ||
        (hud & 3) || !Readable(hud, 6215) || Word(base, hud) != ImageValue(0x820A7768, 0x820ADCF0) || base[hud + 12] != 1 ||
        !free_aim::Target(base, target) || !Readable(target, ImageValue(0x7AC, 0x7B8)) || Word(base, target + ImageValue(0x2DC, 0x2EC)) ||
        Word(base, target + ImageValue(0x7A8, 0x7B4)) || Word(base, target + ImageValue(0x3CC, 0x3DC)) != hover + 0x20) return;
    const uint32_t panel = Word(base, hud + 40);
    SelectedPart part;
    Descriptors set;
    if (!CurrentPart(base, target, part, set) ||
        (part.index && (set.actor ? part.type > 3 : part.type < 4 || part.type > 6)) ||
        base[hud + 6214] != (part.index == 0) || (panel & 3) ||
        !Readable(panel, 60) || Word(base, panel + 56) != part.entity ||
        !EligiblePart(base, set, part.index, part.weapon, target)) return;
    ctx.r[3] = 0;
}
void ClearFreeAimCarMarker(PPCContext& ctx, uint8_t* base) {
    // 823F51A0 completes only the five-piece car layout. The ordinary
    // dismiss path hides the parent, leaving the sixth human sprite live.
    using namespace free_aim_hud;
    const uint32_t hud = uint32_t(ctx.r[31]);
    constexpr uint32_t head = 680 + 5 * 268;
    if (!base || (hud & 3) || !Readable(hud, head + 13) ||
        Word(base, hud) != ImageValue(0x820A7768, 0x820ADCF0) || Word(base, hud + head) != ImageValue(0x820A7DC4, 0x820AE3E4) ||
        base[hud + head + 12] != 1 || !free_aim::Target(base, Target(base))) return;
    base[hud + head + 12] = 0;
}
