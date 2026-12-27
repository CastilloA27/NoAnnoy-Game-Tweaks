#include "senses_core.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace senses {
namespace {

// Title build 1.0.2.1 native ids (ragetools/vi-natives; argument cells in brackets).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;                 // [0] -> Ped
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;              // [0] -> int
constexpr uint64_t IS_PLAYER_PLAYING = 0x93551A734004CA67ull;             // [1] -> BOOL
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ull;          // [3] ped, BOOL -> BOOL
constexpr uint64_t IS_SCREEN_FADED_OUT = 0x20D007B80AB8D37Full;           // [0] -> BOOL
constexpr uint64_t GET_IS_LOADING_SCREEN_ACTIVE = 0x6F9A64F38E2B40A7ull;  // [0] -> BOOL
constexpr uint64_t IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0ull;  // [0] -> BOOL
constexpr uint64_t IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2ull;           // [0] -> BOOL
constexpr uint64_t IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298ull;         // [5] ped, 3 BOOL -> BOOL
constexpr uint64_t IS_PED_IN_COMBAT = 0x9959D871B7A60E03ull;              // [4] ped, ped (none: any) -> BOOL
constexpr uint64_t COUNT_PEDS_IN_COMBAT_WITH = 0x72FB8748ABF848D7ull;     // [3] ped, filter -> int
constexpr uint64_t kCombatFilters[2] = {0, 1u << 29};                     // the two the scripts use for "any"
constexpr uint64_t SPECIAL_ABILITY_ACTIVATE = 0xD4EA5753445EBFF9ull;      // [3] ped, slot
constexpr uint64_t SPECIAL_ABILITY_DEACTIVATE = 0x10FE878A519C8447ull;    // [4] ped, slot, BOOL
constexpr uint64_t GET_SCREEN_COORD = 0x3374F13934AF2850ull;              // [4] Vector3, float*, float* -> BOOL
constexpr uint64_t BLIP_ADD_FOR_COORDS = 0x09692FFDAAB262ACull;           // [3] style, Vector3 -> Blip
constexpr uint64_t BLIP_ADD_MODIFIER = 0x40E921D099D2C9B5ull;             // [2] blip, style
constexpr uint64_t SET_BLIP_SCALE = 0x84D05DA82C78BBE9ull;                // [2] blip, float
constexpr uint64_t REMOVE_BLIP = 0xB8555AB50D3C3625ull;                   // [1] Blip*


constexpr uint32_t blipStyle(const char* s) {  // joaat
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
constexpr uint32_t kDot = blipStyle("blip_style_pickup_object");
constexpr uint32_t kDotColour[kKinds] = {0, blipStyle("blip_style_debug_green"), blipStyle("blip_style_debug_pink"),
                                         blipStyle("blip_style_debug_yellow"), blipStyle("blip_style_debug_red")};
static_assert(blipStyle("blip_style_debug_pink") == 0x9A7FB0BFu, "the hash");

// Title functions (RVA, first bytes), checked once before any is used.
struct Fn { uintptr_t rva; uint8_t head[12]; };
constexpr Fn kHighlight = {0xD0F070, {0x84, 0xD2, 0x75, 0x0F, 0xC5, 0xF0, 0x57, 0xC9, 0x41, 0xB8, 0xFF, 0xFF}};    // (entity, on, priority): a sweep of light over it
constexpr Fn kGlowColour = {0x35D52D0, {0xC5, 0xF8, 0x28, 0x01, 0xC5, 0xF8, 0x29, 0x05, 0x04, 0xDF, 0x57, 0x03}};   // (const float[4]): one for all of them
constexpr Fn kLootClass = {0x51D0BC0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x85, 0xC9}};    // (object) -> class
constexpr Fn kQuery = {0x2672220, {0x56, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x94, 0x24}};
constexpr Fn kPedFromHandle = {0x526E340, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}}; // (&Ped) -> CPed*
constexpr Fn kAbilityComp = {0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE9}};  // (CPed*) -> comp
constexpr Fn kAttachedTo = {0x4DE6230, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}};  // (entity id) -> parent
constexpr Fn kSpeed = {0xC4AB10, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20}};         // reads kSpeedAt
constexpr Fn kAll[] = {kHighlight, kGlowColour, kLootClass, kQuery, kPedFromHandle,
                       kAbilityComp, kAttachedTo, kSpeed};

constexpr uintptr_t kGlowColourAt = 0x6B531E0; // what kGlowColour sets
constexpr uintptr_t kPools = 0xABBE7C0;        // entity pools by type
constexpr uintptr_t kFocusTargets = 0x9E24F60; // what Focus may highlight: a component pool, entity id first
constexpr uint32_t kNoSlot = 0x1FFFF;

// Ability object: vtable, then
constexpr uintptr_t kSpeedOverride = 0x78;     // a time scale above 0 replaces the ability's own
constexpr uintptr_t kActiveFlags = 0xA9, kCountdown = 0xC4;
constexpr uintptr_t kAbilityVtable[2] = {0x62F8CA0, 0x62F94E0};  // slot 0: aiming Focus, slot 1: exploring and driving

constexpr uintptr_t kModel = 0x20, kMatrix = 0x40;            // of an entity: its model, its axes (three float[4])
constexpr uintptr_t kModelMin = 0x30, kModelMax = 0x40;       // of a model

struct Pool { uint64_t data; uint32_t stride, count; uint8_t rest[24]; uint64_t flags; uint32_t mask; };
static_assert(offsetof(Pool, flags) == 0x28 && offsetof(Pool, mask) == 0x30, "layout");

uint64_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
float dist(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

}  // namespace

void Senses::say(const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (h_.log) h_.log(buf);
}

uint64_t Senses::native(uint64_t id, const uint64_t* args, size_t argc) {
    uint64_t r[2] = {0, 0};
    return h_.call(id, args, argc, r, 2) ? r[0] : 0;
}

uint64_t Senses::win64(uintptr_t rva, const uint64_t* args, size_t argc, bool& ok) {
    uint64_t rax = 0;
    if (engine_ != 1) return ok = false;
    ok = h_.callWin64(h_.titleBase + rva, args, argc, &rax);
    if (!ok && ++faults_ >= 3) {
        engine_ = 0;
        say("Leonida Senses: title calls keep failing (+0x%zX): switched off for this session", size_t(rva));
    }
    return ok ? rax : 0;
}

bool Senses::verify() {
    if (!h_.titleBase) {
        say("Leonida Senses: this isn't game build 1.0.2.1: everything stays off");
        return false;
    }
    for (const Fn& f : kAll) {
        uint8_t got[sizeof f.head];
        if (h_.read(h_.titleBase + f.rva, got, sizeof got) && !std::memcmp(got, f.head, sizeof got)) continue;
        say("Leonida Senses: title code at +0x%07zX isn't what it should be: everything stays off", size_t(f.rva));
        return false;
    }
    say("Leonida Senses: game build 1.0.2.1 code found");
    return true;
}

// ---- entities

bool Senses::entityAt(uintptr_t at, Entity& e) {
    uint8_t raw[0x80];
    uint32_t id = 0;
    if (!at || !h_.read(at, raw, sizeof raw) || !h_.read(at + 0x9C, &id, 4)) return false;
    float p[3];
    int16_t sector[2];  // 32 m each
    std::memcpy(p, raw + 0x70, sizeof p);
    std::memcpy(sector, raw + 0x7C, sizeof sector);
    e = {at, id, raw[0x30], {p[0] + 32.f * sector[0], p[1] + 32.f * sector[1], p[2]}};
    return std::isfinite(e.pos.x) && std::isfinite(e.pos.y) && std::isfinite(e.pos.z);
}

// Ids carry a generation, so one that outlived its entity finds nothing.
bool Senses::entityById(uint32_t id, Entity& e) {
    const uint32_t slot = id & kNoSlot;
    uint64_t at = 0;
    Pool p;
    uint32_t f = 0;
    if (slot == kNoSlot || !h_.read(h_.titleBase + kPools + 8 * ((id >> 17) & 0x1F), &at, 8) || !at ||
        !h_.read(uintptr_t(at), &p, sizeof p) || !p.data || slot >= p.count ||
        !h_.read(uintptr_t(p.flags) + 4 * slot, &f, 4) || ((f >> 17) & 0x3FF) != id >> 22 || (f & p.mask) != p.mask)
        return false;
    return entityAt(uintptr_t(p.data) + uintptr_t(slot) * p.stride, e);
}

// ---- state

bool Senses::combat(double now) {
    const uint64_t a[4] = {ped_.a, ped_.b, 0, 0};
    bool fight = flag(IS_PED_IN_COMBAT, a, 4);
    for (uint64_t filter : kCombatFilters) {
        const uint64_t c[3] = {ped_.a, ped_.b, filter};
        fight = fight || int32_t(native(COUNT_PEDS_IN_COMBAT_WITH, c, 3)) > 0;
    }
    if (fight) lastCombat_ = now;
    return now - lastCombat_ < kCombatGrace;
}

bool Senses::abilities() {
    ability_[0] = ability_[1] = 0;
    alignas(16) uint64_t handle[2] = {ped_.a, ped_.b};
    const uint64_t arg = reinterpret_cast<uintptr_t>(handle);
    bool ok = true;
    const uint64_t ped = win64(kPedFromHandle.rva, &arg, 1, ok);
    pedAt_ = uintptr_t(ped);
    const uint64_t comp = ped ? win64(kAbilityComp.rva, &ped, 1, ok) : 0;
    uint64_t at[2] = {0, 0};
    if (!comp || !h_.read(uintptr_t(comp) + 0x70, at, sizeof at)) return false;
    for (int s = 0; s < 2; ++s) {  // only the two Focus classes: other abilities are left alone
        uint64_t vtable = 0;
        if (at[s] && h_.read(uintptr_t(at[s]), &vtable, 8) && vtable == h_.titleBase + kAbilityVtable[s])
            ability_[s] = uintptr_t(at[s]);
    }
    return true;
}

void Senses::poll(double now) {
    uint64_t r[2] = {0, 0};
    Ped p;
    if (h_.call(PLAYER_PED_ID, nullptr, 0, r, 2)) p = {r[0], r[1]};
    if (p != ped_) {
        clear(true);
        ped_ = p;
        limit_ = 0;
        lastCombat_ = -1e9;
    }
    const uint64_t player = uint32_t(native(GET_PLAYER_INDEX)), dead[3] = {p.a, p.b, 1}, car[5] = {p.a, p.b, 0, 0, 0};
    playing_ = (p.a || p.b) && flag(IS_PLAYER_PLAYING, &player, 1) && !flag(IS_PED_DEAD_OR_DYING, dead, 3) &&
               !flag(IS_SCREEN_FADED_OUT) && !flag(GET_IS_LOADING_SCREEN_ACTIVE) && !flag(IS_PLAYER_SWITCH_IN_PROGRESS);
    cutscene_ = flag(IS_CUTSCENE_PLAYING);
    driving_ = playing_ && flag(IS_PED_IN_ANY_VEHICLE, car, 5);
    fight_ = playing_ && combat(now);
    if (playing_) abilities();
    else pedAt_ = ability_[0] = ability_[1] = 0;
}

void Senses::tick(double now, bool ready, bool chord, bool key) {
    markerCount_ = shapeCount_ = 0;
    if (!ready) {  // loading: the world, and everything outlined in it, is gone
        clear(false);
        ped_ = {};
        pedAt_ = ability_[0] = ability_[1] = 0;
        playing_ = active_[0] = active_[1] = chordWas_ = keyWas_ = startedByChord_ = startedByKey_ = false;
        nextPoll_ = 0;
        return;
    }
    if (engine_ < 0) engine_ = verify() ? 1 : 0;
    if (engine_ != 1) return;
    if (now >= nextPoll_) {
        nextPoll_ = now + kPoll;
        poll(now);
    }
    Entity self;
    if (!playing_ || !entityAt(pedAt_, self)) return clear(true);
    me_ = self.pos;
    focus(now, chord, key);

    const bool on = (set.outlines || set.markers || set.dots) && !fight_ && !driving_ && !cutscene_ && now - focusSeen_ > kAfterFocus;
    if (!on) return clear(true);
    if (now >= nextScan_) {
        nextScan_ = now + kScan;
        scan(now);
    }
    if (set.markers) project();
    if (set.outlines && set.style != kSweep) projectShapes();
}

// ---- Focus

void Senses::focus(double now, bool chord, bool key) {
    const bool was = active_[1];
    for (int s = 0; s < 2; ++s) {
        uint8_t f = 0;
        active_[s] = ability_[s] && h_.read(ability_[s] + kActiveFlags, &f, 1) && (f & 2);
        if (active_[s]) focusSeen_ = now;
    }

    // Speed. 0 is the title's own value: no override. Anything else but our 1 belongs to someone else.
    const bool full = set.fullSpeed && !fight_ && !(driving_ && set.slowDriving);
    for (uintptr_t a : ability_) {
        float v = 0;
        const float want = full ? 1.f : 0.f;
        if (!a || !h_.read(a + kSpeedOverride, &v, 4) || v == want || (v != 0.f && v != 1.f)) continue;
        h_.write(a + kSpeedOverride, &want, 4);
    }
    if ((active_[0] || active_[1]) && loggedSpeed_ != int(full)) {
        loggedSpeed_ = int(full);
        say("Leonida Senses: Focus at %s speed (%s)", full ? "full" : "the game's slow", fight_ ? "fight" : driving_ ? "driving" : "on foot");
    }

    // Time limit: the countdown is held where it was when Focus started, except where slow motion stays.
    float left = 0;
    if (ability_[1] && h_.read(ability_[1] + kCountdown, &left, 4) && left > 0 && left < 600) {
        if (!active_[1] || left > limit_) limit_ = left > limit_ ? left : limit_;
        else if (set.noLimit && !fight_ && !(driving_ && set.slowDriving) && left < limit_) {
            h_.write(ability_[1] + kCountdown, &limit_, 4);
            if (!loggedLimit_) say("Leonida Senses: Focus time limit held at %.0f s", double(limit_));
            loggedLimit_ = true;
        }
    }

    // Hold to use: a press that outlasts a tap turns Focus off when it ends.
    if (chord && !chordWas_) {
        chordSince_ = now;
        startedByChord_ = false;
    }
    if (chord && active_[1] && !was) startedByChord_ = true;
    const auto stop = [&] {
        const uint64_t a[4] = {ped_.a, ped_.b, 1, 1};
        if (active_[1]) h_.call(SPECIAL_ABILITY_DEACTIVATE, a, 4, nullptr, 0);
    };
    if (!chord && chordWas_) {
        if (set.hold && startedByChord_ && now - chordSince_ >= kHoldTime) stop();
        startedByChord_ = false;
    }
    chordWas_ = chord;
    if (key && !keyWas_ && !active_[1] && ability_[1] && !cutscene_) {
        const uint64_t a[3] = {ped_.a, ped_.b, 1};
        h_.call(SPECIAL_ABILITY_ACTIVATE, a, 3, nullptr, 0);
        startedByKey_ = true;
    }
    if (!key && keyWas_) {
        if (startedByKey_) stop();
        startedByKey_ = false;
    }
    keyWas_ = key;
}

// ---- outlines

void Senses::drawing(bool on) {
    alignas(16) float c[4] = {};
    if (on) {
        if (!drawing_ && !h_.read(h_.titleBase + kGlowColourAt, titleColour_, sizeof titleColour_)) return;
        const float b = float(set.brightness < 10 ? 10 : set.brightness > 100 ? 100 : set.brightness) / 100.f;
        for (int i = 0; i < 3; ++i) c[i] = set.sweep[i] * b;
        if (drawing_ && !std::memcmp(c, colour_, sizeof colour_)) return;
        std::memcpy(colour_, c, sizeof colour_);
    } else {
        if (!drawing_) return;
        std::memcpy(c, titleColour_, sizeof c);
    }
    const uint64_t a = reinterpret_cast<uintptr_t>(c);
    bool ok = true;
    win64(kGlowColour.rva, &a, 1, ok);
    drawing_ = on;
}

void Senses::outline(Target& t, bool on) {
    if (on == t.shown) return;
    t.shown = on;
    Entity e;
    if (!entityById(t.id, e)) return;
    const uint64_t a[3] = {e.at, on, 5};
    bool ok = true;
    win64(kHighlight.rva, a, 3, ok);
}

// WORLD false: the entities are gone with the old world, so nothing is touched but our own books and the user bit.
void Senses::clear(bool world) {
    for (int i = 0; i < count_; ++i) {
        if (world) {
            outline(targets_[i], false);
            dropDot(targets_[i]);
        }
    }
    count_ = 0;
    drawing(false);
}

void Senses::offer(const Entity& e, Kind kind, float range) {
    if (!set.show[kind] || e.id == 0) return;
    const float d = dist(e.pos.x - me_.x, e.pos.y - me_.y, e.pos.z - me_.z);
    if (d > range) return;
    // Held, worn or carried by someone, or part of a vehicle.
    const uint64_t id = e.id;
    bool ok = true;
    const uint64_t parent = win64(kAttachedTo.rva, &id, 1, ok);
    uint8_t type = 0;
    if (!ok || (parent && (!h_.read(uintptr_t(parent) + 0x30, &type, 1) || type == 2 || type == 3))) return;
    Target* t = nullptr;
    for (int i = 0; i < count_ && !t; ++i)
        if (targets_[i].id == e.id) t = &targets_[i];
    if (t && t->seen) return;  // loot comes first, so a lootable on Focus's list keeps its colour
    if (!t) {
        if (count_ == kMaxTargets) return;
        t = &targets_[count_++];
        *t = {};
        t->id = e.id;
        t->kind = kind;
    } else if (t->kind != kind) {
        t->kind = kind;
        dropDot(*t);
    }
    t->seen = true;
    t->pos = e.pos;
    t->dist = d / range;
}

void Senses::scan(double) {
    for (int i = 0; i < count_; ++i) targets_[i].seen = false;
    const float range = float(set.range < 5 ? 5 : set.range > 50 ? 50 : set.range);
    int objects = 0, listed = 0;

    // Loot: the title's nearby objects, sorted by the class Focus uses for its colours.
    void* found[kMaxObjects];
    const float centre[4] = {me_.x, me_.y, me_.z, 0};
    objects = h_.query(h_.titleBase + kQuery.rva, centre, range, found, kMaxObjects);
    if (objects < 0 && ++faults_ >= 3) {
        engine_ = 0;
        say("Leonida Senses: the object query keeps failing: switched off for this session");
        return;
    }
    for (int i = 0; i < objects && i < kMaxObjects && engine_ == 1; ++i) {
        Entity e;
        if (!entityAt(reinterpret_cast<uintptr_t>(found[i]), e) || e.type != 4) continue;
        const uint64_t a = e.at;
        bool ok = true;
        const uint8_t c = uint8_t(win64(kLootClass.rva, &a, 1, ok));
        if (!ok) break;
        if (c == 1) offer(e, kCash, range);
        else if (c == 2) offer(e, kDrugs, range);
        else if (c == 3 || c == 4) offer(e, kWeapons, range);
        else if (c == 5 || c == 7 || c == 8) offer(e, kValuables, range);
    }

    // Doors and usable things: the list Focus itself goes through. Buildings on it (for their ladders) would glow whole.
    uint64_t at = 0;
    Pool p;
    if (set.show[kUsable] && h_.read(h_.titleBase + kFocusTargets, &at, 8) && at && h_.read(uintptr_t(at), &p, sizeof p) &&
        p.data && p.count <= 4096 && p.stride >= 4) {
        for (uint32_t i = 0; i < p.count; ++i) {
            uint32_t f = 0, id = 0;
            Entity e;
            if (!h_.read(uintptr_t(p.flags) + 4 * i, &f, 4) || (f & p.mask) != p.mask ||
                !h_.read(uintptr_t(p.data) + uintptr_t(i) * p.stride, &id, 4) || !entityById(id, e) || e.type == 1 || e.type == 3)
                continue;
            ++listed;
            offer(e, kUsable, range < kUsableRange ? range : kUsableRange);
        }
    }

    for (int i = 0; i < count_;) {  // gone, taken or out of range
        if (targets_[i].seen) { ++i; continue; }
        outline(targets_[i], false);
        dropDot(targets_[i]);
        targets_[i] = targets_[--count_];
    }
    if (engine_ != 1) return;
    const bool draw = set.outlines && count_ > 0 && (set.style == kSweep || set.style == kSweepOutline);
    if (draw) drawing(true);
    for (int i = 0; i < count_; ++i) outline(targets_[i], draw);
    if (!draw) drawing(false);
    syncDots();

    ++scans_;
    if ((count_ && !loggedFirst_) || scans_ % 1500 == 0) {
        loggedFirst_ = loggedFirst_ || count_;
        int by[kKinds] = {};
        for (int i = 0; i < count_; ++i) ++by[targets_[i].kind];
        say("Leonida Senses: showing %d (usable %d, cash %d, drugs %d, valuables %d, weapons %d) of %d objects, %d on Focus's list",
            count_, by[kUsable], by[kCash], by[kDrugs], by[kValuables], by[kWeapons], objects, listed);
    }
}

// ---- markers and minimap dots: loot only

int Senses::markers(Marker* out, int cap) const {
    const int n = markerCount_ < cap ? markerCount_ : cap;
    std::memcpy(out, markers_, size_t(n) * sizeof(Marker));
    return n;
}

int Senses::shapes(Shape* out, int cap) const {
    const int n = shapeCount_ < cap ? shapeCount_ : cap;
    std::memcpy(out, shapes_, size_t(n) * sizeof(Shape));
    return n;
}

bool Senses::onScreen(const Vec& v, float& sx, float& sy) {
    alignas(16) const float at[4] = {v.x, v.y, v.z, 0};
    alignas(16) float x[4] = {-1, 0, 0, 0}, y[4] = {-1, 0, 0, 0};
    uint64_t a[4];
    std::memcpy(a, at, 16);
    a[2] = reinterpret_cast<uintptr_t>(x);
    a[3] = reinterpret_cast<uintptr_t>(y);
    if (!flag(GET_SCREEN_COORD, a, 4)) return false;
    sx = x[0], sy = y[0];
    return sx >= 0 && sx <= 1 && sy >= 0 && sy <= 1;
}

void Senses::projectShapes() {
    for (int i = 0; i < count_ && shapeCount_ < kMaxShapes; ++i) {
        const Target& t = targets_[i];
        Entity e;
        uint64_t model = 0;
        float m[3][4], lo[3], hi[3];
        if (!entityById(t.id, e) || !h_.read(e.at + kModel, &model, 8) || !model || !h_.read(e.at + kMatrix, m, sizeof m) ||
            !h_.read(uintptr_t(model) + kModelMin, lo, sizeof lo) || !h_.read(uintptr_t(model) + kModelMax, hi, sizeof hi))
            continue;
        bool ok = true;
        for (int k = 0; k < 3; ++k) ok = ok && hi[k] > lo[k] && hi[k] - lo[k] < 12;
        Shape& s = shapes_[shapeCount_];
        for (int c = 0; c < 8 && ok; ++c) {  // partly off screen: not drawn
            const float l[3] = {c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]};
            const Vec v = {e.pos.x + l[0] * m[0][0] + l[1] * m[1][0] + l[2] * m[2][0],
                           e.pos.y + l[0] * m[0][1] + l[1] * m[1][1] + l[2] * m[2][1],
                           e.pos.z + l[0] * m[0][2] + l[1] * m[1][2] + l[2] * m[2][2]};
            ok = onScreen(v, s.at[c][0], s.at[c][1]);
        }
        if (!ok) continue;
        uint8_t p[8] = {0, 1, 2, 3, 4, 5, 6, 7}, h[17];
        std::sort(p, p + 8, [&](uint8_t a, uint8_t b) { return s.at[a][0] != s.at[b][0] ? s.at[a][0] < s.at[b][0] : s.at[a][1] < s.at[b][1]; });
        const auto turn = [&](uint8_t a, uint8_t b, uint8_t c) {
            return (s.at[b][0] - s.at[a][0]) * (s.at[c][1] - s.at[a][1]) - (s.at[b][1] - s.at[a][1]) * (s.at[c][0] - s.at[a][0]);
        };
        int n = 0;  // monotone chain: one side, then the other
        for (int k = 0; k < 8; h[n++] = p[k++]) while (n >= 2 && turn(h[n - 2], h[n - 1], p[k]) <= 0) --n;
        const int side = n + 1;
        for (int k = 6; k >= 0; h[n++] = p[k--]) while (n >= side && turn(h[n - 2], h[n - 1], p[k]) <= 0) --n;
        s.hulls = std::min(n - 1, 8);
        std::memcpy(s.hull, h, size_t(s.hulls));
        s.alpha = 1 - .6f * t.dist;
        s.kind = t.kind;
        ++shapeCount_;
    }
}

void Senses::project() {
    for (int i = 0; i < count_ && markerCount_ < kMaxMarkers; ++i) {
        const Target& t = targets_[i];
        if (t.kind == kUsable) continue;
        float x, y;
        if (!onScreen({t.pos.x, t.pos.y, t.pos.z + .25f}, x, y) || !(x > .02f && x < .98f && y > .02f && y < .98f)) continue;
        markers_[markerCount_++] = {x, y, 1 - .6f * t.dist, t.kind};
    }
}

void Senses::dropDot(Target& t) {
    if (!t.dot) return;
    alignas(16) int32_t blip[4] = {t.dot, 0, 0, 0};
    const uint64_t a = reinterpret_cast<uintptr_t>(blip);
    h_.call(REMOVE_BLIP, &a, 1, nullptr, 0);
    t.dot = 0;
}

void Senses::syncDots() {
    int dots = 0;
    for (int i = 0; i < count_; ++i) {
        if (!set.dots) dropDot(targets_[i]);
        dots += targets_[i].dot != 0;
    }
    for (int i = 0; set.dots && i < count_ && dots < kMaxDots; ++i) {
        Target& t = targets_[i];
        if (t.dot || t.kind == kUsable) continue;
        alignas(16) const float at[4] = {t.pos.x, t.pos.y, t.pos.z, 0};
        uint64_t a[3] = {kDot, 0, 0};
        std::memcpy(a + 1, at, 16);
        t.dot = int32_t(native(BLIP_ADD_FOR_COORDS, a, 3));
        if (!t.dot) return;
        const uint64_t colour[2] = {uint32_t(t.dot), kDotColour[t.kind]}, scale[2] = {uint32_t(t.dot), bits(.6f)};
        h_.call(BLIP_ADD_MODIFIER, colour, 2, nullptr, 0);
        h_.call(SET_BLIP_SCALE, scale, 2, nullptr, 0);
        ++dots;
    }
}

}  // namespace senses
