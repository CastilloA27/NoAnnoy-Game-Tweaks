#include "wellfed_core.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace wellfed {
namespace {

// Title build 1.0.2.1 native ids (ragetools/vi-natives; argument cells in brackets, a Ped is two).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;                 // [0] -> Ped
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;              // [0] -> int
constexpr uint64_t IS_PLAYER_PLAYING = 0x93551A734004CA67ull;             // [1] player -> BOOL
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ull;          // [3] ped, BOOL -> BOOL
constexpr uint64_t IS_SCREEN_FADED_OUT = 0x20D007B80AB8D37Full;           // [0] -> BOOL
constexpr uint64_t GET_IS_LOADING_SCREEN_ACTIVE = 0x6F9A64F38E2B40A7ull;  // [0] -> BOOL
constexpr uint64_t IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0ull;  // [0] -> BOOL
constexpr uint64_t IS_SPECIAL_ABILITY_ENABLED = 0xA062B76B21937A68ull;    // [3] ped, slot -> BOOL
// The buffs food and drink give: (ped, on, silent). Each sets the player's boost modifier (health status flag 10,
// stamina modifier type 0xB, special-ability modifier type 0xC in slot 2) and tells the HUD.
constexpr uint64_t SET_BOOST[kBoosts] = {
    0xB47AFE1F79A7F3ABull,  // _SET_PLAYER_HEALTH_BOOST_ACTIVE
    0x5C7300FDB87C96D6ull,  // _SET_PLAYER_STAMINA_BOOST_ACTIVE
    0x21568C7116B0B85Bull,  // _SET_PLAYER_SPECIAL_ABILITY_BOOST_ACTIVE
};
constexpr const char* kBoostName[kBoosts] = {"health", "stamina", "Focus"};
constexpr uint64_t SET_HEALTH_RECHARGE_MULTIPLIER = 0x57C5EAAF21E4E6F8ull;  // [3] ped, float
// Read-outs for the log.
constexpr uint64_t GET_ENTITY_HEALTH = 0x158C3F087DC97878ull;               // [2] -> int
constexpr uint64_t GET_PED_MAX_HEALTH = 0x17CDB10CB8FF5BE9ull;              // [2] -> int
constexpr uint64_t GET_PED_STAMINA = 0x76C5574A88A5E358ull;                 // [2] -> float
constexpr uint64_t GET_PED_MAX_STAMINA = 0x49EC11AA34BD501Dull;             // [2] -> float
constexpr uint64_t GET_SPECIAL_ABILITY_METER = 0xCB46515410D66217ull;       // [3] ped, slot -> float
// Focus: the scripts treat ability slots 0 and 1 alike. The meter is set as a fraction of its maximum.
constexpr uint64_t IS_SPECIAL_ABILITY_ACTIVE = 0x82569A0F4E9DDC34ull;       // [3] ped, slot -> BOOL
constexpr uint64_t SET_SPECIAL_ABILITY_METER = 0x74C5D2DAF356C98Eull;       // [4] ped, slot, float 0..1
// The scripts' own test for a fight: the player is in combat with anyone, or anyone is with the player.
constexpr uint64_t IS_PED_IN_COMBAT = 0x9959D871B7A60E03ull;                // [4] ped, ped (none: any) -> BOOL
constexpr uint64_t COUNT_PEDS_IN_COMBAT_WITH = 0x72FB8748ABF848D7ull;       // [3] ped, filter -> int
constexpr uint64_t kCombatFilters[2] = {0, 1u << 29};                       // the two the scripts use for "any"

// Title functions (RVA, first bytes) the boost and hunger checks call. Each only looks things up.
struct Fn {
    uintptr_t rva;
    uint8_t head[8];
};
constexpr Fn kPedFromHandle = {0x526E340, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F}};  // (&Ped) -> CPed*
constexpr Fn kHasStatusFlag = {0x2B80FF0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}};  // (CPed*, flag) -> bool
constexpr Fn kStaminaComp = {0x50DBE50, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}};    // (entity id) -> comp
constexpr Fn kListHas = {0x037BC80, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00}};        // (count, data, type)
constexpr Fn kAbilityComp = {0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C}};    // (CPed*) -> comp
constexpr Fn kAbilitySlot = {0x5A0DE80, {0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x89, 0xC8}};    // (a, b, slot) -> slot
constexpr Fn kSlotModifiers = {0x02837D0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xF6, 0x81, 0xAC}};  // (slot) -> list
constexpr Fn kSlotMeter = {0x0388C40, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xF6, 0x81, 0xAC}};     // (slot) -> meter
constexpr Fn kHealthComp = {0x5049640, {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15}};     // (entity id) -> comp
constexpr Fn kAll[] = {kPedFromHandle, kHasStatusFlag, kStaminaComp, kListHas,
                       kAbilityComp,   kAbilitySlot,   kSlotModifiers, kSlotMeter, kHealthComp};
constexpr uint32_t kHealthBoostFlag = 10, kStaminaModifier = 0xB, kFocusModifier = 0xC, kFocusSlot = 2;

// The story VM's memory: its base and size, and the type word at the head of the character map (all RVAs). Found by
// Kerosene (Daniel210191's #134, selebate's #328). The objects are the scripts' own; field N of a class sits at 8 + N.
constexpr uintptr_t kArenaBase = 0xABCE178, kArenaSize = 0xABCE1B0, kMapType = 0xABC4750;
constexpr size_t kArenaMax = 64u << 20, kChunksPerTick = 16;
constexpr uint32_t kLeadKey[2] = {0x072B3FF4u, 0xD058819Fu}, kLeadScope[2] = {0x25350E5Cu, 0xB3634B85u};
constexpr const char* kLeadName[2] = {"Jason", "Lucia"};
constexpr int32_t kMealEvent = 9;

struct MapHeader { uint64_t type; uint32_t count, capacity; uint64_t stride, flags, descriptor; };
struct MapEntry { uint64_t bucket, key, owner; };
struct Owner {                   // gamemodes' per-character object
    uint8_t head[12];
    uint32_t character, index, scope;
    uint8_t rest[56];
    uint64_t physique;           // +0x50
    uint32_t flags;              // +0x58: bit 2 suspends the hunger update
    uint32_t pad;
    int32_t clock;               // +0x60: game time at the last update
    uint8_t rest2[28];
    uint8_t tired, hungry;       // +0x80, +0x81
};
struct EventList { uint64_t type, array; uint32_t size, pad; };
struct EventArray { uint64_t type; uint32_t capacity, unused, stride; uint8_t rest[20]; };
struct Event { int32_t time, kind; };
static_assert(sizeof(MapHeader) == 40 && sizeof(MapEntry) == 24 && sizeof(EventArray) == 40 && sizeof(Event) == 8 &&
              offsetof(Owner, physique) == 0x50 && offsetof(Owner, flags) == 0x58 && offsetof(Owner, clock) == 0x60 &&
              offsetof(Owner, tired) == 0x80, "layout");
constexpr uintptr_t kPhysiqueEvents = 0x70;

uint64_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
float fromBits(uint64_t cell) {
    const uint32_t u = uint32_t(cell);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

}  // namespace

void WellFed::say(const char* fmt, ...) {
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (h_.log) h_.log(buf);
}

uint64_t WellFed::call1(uint64_t id, const uint64_t* args, size_t argc) {
    uint64_t r[2] = {0, 0};
    return h_.call(id, args, argc, r, 2) ? r[0] : 0;
}

float WellFed::callFloat(uint64_t id, const uint64_t* args, size_t argc) {
    uint64_t r[2] = {0, 0};
    return h_.call(id, args, argc, r, 2) ? fromBits(r[0]) : -1.f;
}

WellFed::Ped WellFed::me() {
    uint64_t r[2] = {0, 0};
    Ped p;
    if (h_.call(PLAYER_PED_ID, nullptr, 0, r, 2)) p = {r[0], r[1]};
    return p;
}

bool WellFed::steady(Ped p, bool& dead) {
    const uint64_t player = uint32_t(call1(GET_PLAYER_INDEX));
    const uint64_t a[3] = {p.a, p.b, 1};
    dead = (call1(IS_PED_DEAD_OR_DYING, a, 3) & 0xFF) != 0;
    return !dead && (call1(IS_PLAYER_PLAYING, &player, 1) & 0xFF) && !(call1(IS_SCREEN_FADED_OUT) & 0xFF) &&
           !(call1(GET_IS_LOADING_SCREEN_ACTIVE) & 0xFF) && !(call1(IS_PLAYER_SWITCH_IN_PROGRESS) & 0xFF);
}

void WellFed::setBuffs(bool on) {
    if (on == buffs_) return;
    buffs_ = on;
    say("Well Fed: buffs %s", on ? "on: applied now and kept on" : "off: the ones on now run out as usual");
    if (on) pending_ = true;  // apply them at the next steady poll
}

void WellFed::setNoHunger(bool on) {
    if (on == noHunger_) return;
    noHunger_ = on;
    hungerHeld_ = false;
    forgetMeals();
    say("Well Fed: no hunger %s", on ? "on" : "off: the leads get hungry 28 game hours after their last meal again");
}

void WellFed::setKeepFocus(bool on) {
    if (on == keepFocus_) return;
    keepFocus_ = on;
    forgetFocus();
    say("Well Fed: Focus %s", on ? "drains only in combat" : "drains as usual");
}

void WellFed::tick(double now, bool ready) {
    if (!ready) {
        if (ped_.valid()) say("Well Fed: player gone (loading or menu): buffs again once the world is back");
        ped_ = {};
        pending_ = true;
        steadySince_ = -1;
        hungerHeld_ = false;
        forgetMeals();
        forgetFocus();
        return;
    }
    if (searching_) searchStep(now);
    if (keepFocus_ && engine_ == 1 && !pending_ && steadySince_ >= 0) holdFocus(ped_, now);  // every frame
    if (now < nextPoll_) return;
    nextPoll_ = now + kPoll;
    if (engine_ < 0) engine_ = verifyEngine() ? 1 : 0;

    const Ped p = me();
    if (!p.valid()) {
        pending_ = true;
        steadySince_ = -1;
        return;
    }
    if (p != ped_) {
        if (ped_.valid()) say("Well Fed: new player ped (load or character switch)");
        ped_ = p;
        pending_ = true;
        steadySince_ = -1;
        hungerHeld_ = false;
        hungerField_ = -1;
        forgetFocus();
    }
    bool dead = false;
    if (!steady(p, dead)) {
        if (dead && !pending_) say("Well Fed: wasted: buffs again after the respawn");
        if (dead) pending_ = true;
        steadySince_ = -1;
        forgetFocus();
        return;
    }
    if (steadySince_ < 0) steadySince_ = now;
    if (pending_) {
        if (now - steadySince_ < kSettle) return;
        pending_ = false;
        if (buffs_) {
            const Stats before = stats(p);
            const bool all[kBoosts] = {true, true, true};
            apply(p, false, all);  // not silent: the HUD shows them as buffed, as after a drink
            logStats("session buffs: before", before);
            logStats("session buffs: after", stats(p));
        }
        nextMaintain_ = now + kMaintain;
        nextHunger_ = now;
    }
    if (buffs_ && now >= nextMaintain_) {
        nextMaintain_ = now + kMaintain;
        maintain(p, now);
    }
    if (noHunger_ && now >= nextHunger_) {
        nextHunger_ = now + kHungerPoll;
        hunger(p, now);
        feed(now);
    }
}

void WellFed::apply(Ped p, bool silent, const bool which[kBoosts]) {
    for (int b = 0; b < kBoosts; ++b) {
        if (!which[b]) continue;
        if (b == kFocus) {
            const uint64_t a[3] = {p.a, p.b, 0};
            if (!(call1(IS_SPECIAL_ABILITY_ENABLED, a, 3) & 0xFF)) continue;  // Focus not unlocked for this character
        }
        const uint64_t a[4] = {p.a, p.b, 1, silent ? 1u : 0u};
        h_.call(SET_BOOST[b], a, 4, nullptr, 0);
    }
}

void WellFed::maintain(Ped p, double now) {
    if (engine_ != 1) return;
    const uintptr_t ped = pedPointer(p);
    const int flags = ped ? boostFlags(ped) : -1;
    if (flags < 0) return;
    for (int b = 0; b < kBoosts; ++b) {
        if (flags & (1 << b) || now - lastRetry_[b] < kRetry) continue;
        if (b == kFocus) {
            const uint64_t a[3] = {p.a, p.b, 0};
            if (!(call1(IS_SPECIAL_ABILITY_ENABLED, a, 3) & 0xFF)) continue;
        }
        lastRetry_[b] = now;
        bool one[kBoosts] = {false, false, false};
        one[b] = true;
        apply(p, true, one);
        const unsigned n = ++reapplied_[b];
        if (n <= 3 || n % 25 == 0) say("Well Fed: %s buff had run out: on again (%u so far this session)", kBoostName[b], n);
    }
}

bool WellFed::inCombat(Ped p, double now) {
    const uint64_t a[4] = {p.a, p.b, 0, 0};
    bool fight = (call1(IS_PED_IN_COMBAT, a, 4) & 0xFF) != 0;
    for (uint64_t filter : kCombatFilters) {
        const uint64_t c[3] = {p.a, p.b, filter};
        fight = fight || int32_t(call1(COUNT_PEDS_IN_COMBAT_WITH, c, 3)) > 0;
    }
    if (fight) lastCombat_ = now;
    return now - lastCombat_ < kCombatGrace;
}

float WellFed::focusMax(Ped p, int slot) {
    bool ok = true;
    const uint64_t ped = pedPointer(p);
    const uintptr_t ability = ped ? uintptr_t(win64(kAbilityComp.rva, &ped, 1, ok)) : 0;
    uint64_t s = 0;
    if (!ability || !h_.read(ability + 0x70 + 8 * size_t(slot), &s, 8) || !s) return 0;
    const uintptr_t meter = uintptr_t(win64(kSlotMeter.rva, &s, 1, ok));
    float max[2] = {0, 0};  // the second replaces the first while it is set, as in the setter
    if (!ok || !meter || !h_.read(meter + 0x38, max, sizeof max)) return 0;
    return max[1] > 0 ? max[1] : max[0];
}

// Whatever Focus loses outside combat is put back the same frame. In combat, and when the game sets the meter itself
// (a drop too big for a drain), the new level is the one to hold.
void WellFed::holdFocus(Ped p, double now) {
    if (me() != p) return forgetFocus();
    for (int slot = 0; slot < 2; ++slot) {
        Meter& m = meters_[slot];
        const uint64_t a[3] = {p.a, p.b, uint64_t(slot)};
        if (!(call1(IS_SPECIAL_ABILITY_ENABLED, a, 3) & 0xFF)) {
            m = {};
            continue;
        }
        const bool wasActive = m.active;
        m.active = (call1(IS_SPECIAL_ABILITY_ACTIVE, a, 3) & 0xFF) != 0;
        const float level = callFloat(GET_SPECIAL_ABILITY_METER, a, 3);
        if (!std::isfinite(level) || level < 0) {
            m.level = -1;
            continue;
        }
        if (m.level < 0 || level >= m.level) {
            m.level = level;
            continue;
        }
        const float max = focusMax(p, slot);
        const bool jump = m.level - level > kFocusJump * max;
        const bool setByGame = jump && (level <= 0 || !(m.active || wasActive));  // starting Focus may cost a chunk
        if (!(max > 0) || setByGame || inCombat(p, now)) {
            m.level = level;
            continue;
        }
        const float want = m.level < max ? m.level : max;  // the maximum drops when the Focus buff ends
        const uint64_t set[4] = {p.a, p.b, uint64_t(slot), bits(want / max)};
        h_.call(SET_SPECIAL_ABILITY_METER, set, 4, nullptr, 0);
        const float after = callFloat(GET_SPECIAL_ABILITY_METER, a, 3);
        if (!(after >= want - 0.01f * max)) {
            if (!holdWarned_) say("Well Fed: Focus could not be put back (%.2f, wanted %.2f)", double(after), double(want));
            holdWarned_ = true;
            m.level = after;
            continue;
        }
        m.level = want;  // not AFTER, so rounding can't add up
        if (now - lastHold_ > 2) {
            const unsigned n = ++holds_;
            if (n <= 5 || n % 25 == 0)
                say("Well Fed: Focus used outside combat: kept at %.2f of %.2f (%u so far this session)", double(want),
                    double(max), n);
        }
        lastHold_ = now;
    }
}

void WellFed::hunger(Ped p, double) {
    if (engine_ != 1) {
        if (!hungerWarned_) say("Well Fed: no hunger needs game build 1.0.2.1's code, which isn't there: it stays off");
        hungerWarned_ = true;
        return;
    }
    const uintptr_t ped = pedPointer(p);
    uintptr_t addr = 0;
    float v = 0;
    if (!ped || !healthRechargeAddr(ped, addr) || !readFloat(addr, v)) return;
    if (hungerField_ < 0) hungerField_ = probeHungerField(p, addr, v) ? 1 : 0;
    if (hungerField_ != 1) return;
    if (std::fabs(v - kHungryRecharge) < 1e-4f) {
        const uint64_t a[3] = {p.a, p.b, bits(1.f)};
        h_.call(SET_HEALTH_RECHARGE_MULTIPLIER, a, 3, nullptr, 0);
        float after = -1;
        readFloat(addr, after);
        if (!hungerHeld_) say("Well Fed: hungry (health regeneration x%.2f): back to x%.2f", double(v), double(after));
        hungerHeld_ = true;
        ++hungerLifts_;
    } else if (hungerHeld_ && std::fabs(v - 1.f) > 1e-4f) {
        hungerHeld_ = false;  // something else set its own rate: leave it
    }
}

// Once per ped, before relying on it: the field read must be the one _SET_HEALTH_RECHARGE_MULTIPLIER writes. Set a
// probe value through the native, read it back, and put the old value back, all in this one script frame.
bool WellFed::probeHungerField(Ped p, uintptr_t addr, float v) {
    const float probe = v + 0.125f;
    uint64_t a[3] = {p.a, p.b, bits(probe)};
    h_.call(SET_HEALTH_RECHARGE_MULTIPLIER, a, 3, nullptr, 0);
    float seen = -1, back = -1;
    readFloat(addr, seen);
    a[2] = bits(v);
    h_.call(SET_HEALTH_RECHARGE_MULTIPLIER, a, 3, nullptr, 0);
    readFloat(addr, back);
    const bool ok = seen == probe && back == v;
    if (ok)
        say("Well Fed: health regeneration read-out confirmed (x%.2f now)", double(v));
    else
        say("Well Fed: health regeneration read-out doesn't follow the game (%.3f -> %.3f -> %.3f): rate left alone",
            double(v), double(seen), double(back));
    return ok;
}

// ---- the meal records
//
// gamemodes keeps an event list per lead; event 9 is the last meal. Every update it reloads that time, and the lead is
// hungry once it is 28 game hours old: the HUD notice, the pause menu's condition and the slower regeneration all follow.
// A snack only stamps event 9 with the clock, so that is all this does, for both leads.

void WellFed::forgetMeals() {
    searching_ = false;
    arena_ = {};
    for (int who = 0; who < 2; ++who) {
        leads_[who] = {};
        wasHungry_[who] = reported_[who] = false;
    }
    nextSearch_ = 0;
    searchPause_ = kSearchRetry;
    searches_ = 0;
}

WellFed::Arena WellFed::arena() {
    uint64_t base = 0, size = 0;
    if (!h_.read(h_.titleBase + kArenaBase, &base, 8) || !h_.read(h_.titleBase + kArenaSize, &size, 8) || !base ||
        base % 8 || size < 4096 || size > kArenaMax || base > UINTPTR_MAX - size)
        return {};
    Arena a;
    a.base = uintptr_t(base);
    a.size = size_t(size);
    return a;
}

// Every link is checked each time: a stale entry, a freed object or a saved copy of one is never written to.
bool WellFed::resolve(int who, uintptr_t entry, uintptr_t& owner) {
    MapEntry e;
    Owner o;
    uint32_t character = 0;
    if (!entry || !at(entry, e) || e.key != kLeadKey[who] || !at(uintptr_t(e.owner), o) ||
        o.character != kLeadKey[who] || o.index != uint32_t(who) || o.scope != kLeadScope[who] ||
        !at(uintptr_t(o.physique) + 8, character) || character != kLeadKey[who])
        return false;
    owner = uintptr_t(e.owner);
    return true;
}

void WellFed::inspectMap(uintptr_t map) {
    MapHeader h;
    if (!at(map, h) || h.stride != sizeof(MapEntry) || !h.count || h.count > h.capacity || h.capacity > 256) return;
    for (uint32_t i = 0; i < h.capacity; ++i) {
        const uintptr_t entry = map + sizeof h + i * sizeof(MapEntry);
        for (int who = 0; who < 2; ++who) {
            uintptr_t owner = 0;
            if (!resolve(who, entry, owner)) continue;
            if (found_[who].entry && found_[who].owner != owner) ambiguous_[who] = true;
            found_[who] = {entry, owner};
        }
    }
}

// Up to 1 MiB a frame, so a full search of the 64 MiB takes about a second and never stalls one.
void WellFed::searchStep(double now) {
    const uint64_t type = h_.titleBase + kMapType;
    for (size_t n = 0; n < kChunksPerTick && searchAt_ < arena_.size; ++n, searchAt_ += kChunk) {
        const size_t len = arena_.size - searchAt_ < kChunk ? arena_.size - searchAt_ : kChunk;
        if (!h_.read(arena_.base + searchAt_, chunk_, len)) continue;
        for (size_t i = 0; i < len / 8; ++i)
            if (chunk_[i] == type) inspectMap(arena_.base + searchAt_ + i * 8);
    }
    if (searchAt_ < arena_.size) return;
    searching_ = false;
    ++searches_;
    bool any = false, all = true;
    for (int who = 0; who < 2; ++who) {
        if (!leads_[who].entry && !ambiguous_[who]) leads_[who] = found_[who];  // one already known stays
        any = any || leads_[who].entry;
        all = all && leads_[who].entry;
    }
    if (any) nextHunger_ = now;
    if (all) {
        searchPause_ = kSearchRetry;
    } else {
        if (!any && (searches_ == 1 || searches_ == 5))
            say("Well Fed: no meal record found in the story's memory%s (search %u): trying again",
                ambiguous_[0] || ambiguous_[1] ? ", or more than one" : "", searches_);
        nextSearch_ = now + searchPause_;
        searchPause_ = searchPause_ * 2 < 60 ? searchPause_ * 2 : 60;
    }
}

bool WellFed::meal(uintptr_t owner, Meal& m) {
    Owner o;
    uint64_t listAt = 0;
    EventList list;
    EventArray array;
    if (!at(owner, o) || o.clock <= 0 || !at(uintptr_t(o.physique) + kPhysiqueEvents, listAt) ||
        !at(uintptr_t(listAt), list) || !list.size || !at(uintptr_t(list.array), array) ||
        array.stride != sizeof(Event) || array.capacity > 64 || list.size > array.capacity)
        return false;
    m = {};
    m.clock = o.clock;
    m.held = (o.flags & 4) != 0;
    m.hungry = o.hungry != 0;
    for (uint32_t i = list.size; i-- > 0;) {  // the game takes the last one too
        const uintptr_t slot = uintptr_t(list.array) + sizeof array + i * sizeof(Event);
        Event e;
        if (!at(slot, e)) return false;
        if (e.kind != kMealEvent) continue;
        m.slot = slot;
        m.time = e.time;
        return e.time > 0;
    }
    return false;
}

void WellFed::feed(double now) {
    if (engine_ != 1 || searching_) return;
    const Arena live = arena();
    if (live.base != arena_.base || live.size != arena_.size) {
        forgetMeals();  // a new session's memory
        arena_ = live;
    }
    if (!arena_.base) return;

    bool all = true;
    for (int who = 0; who < 2; ++who) {
        uintptr_t owner = 0;
        if (!resolve(who, leads_[who].entry, owner)) {
            leads_[who] = {};
            all = false;
            continue;
        }
        Meal m;
        if (!meal(owner, m)) continue;
        const int64_t age = int64_t(m.clock) - m.time;
        if (!reported_[who]) {
            reported_[who] = true;
            say("Well Fed: %s's meal record found: last meal %.1f game hours ago, %shungry", kLeadName[who],
                double(age) / 3600, m.hungry ? "" : "not ");
        }
        if (wasHungry_[who] && !m.hungry) say("Well Fed: %s is no longer hungry", kLeadName[who]);
        wasHungry_[who] = m.hungry;
        if (m.held || age < kMealRefresh) continue;
        const bool ok = h_.write && h_.write(m.slot, &m.clock, sizeof m.clock);
        int32_t back = 0;
        const bool stuck = ok && at(m.slot, back) && back == m.clock;
        ++meals_;
        if (meals_ <= 5 || m.hungry || !stuck)
            say("Well Fed: %s fed (last meal was %.1f game hours ago%s)%s", kLeadName[who], double(age) / 3600,
                m.hungry ? ", hungry" : "", stuck ? "" : ": the write FAILED");
    }
    if (!all && now >= nextSearch_) {
        searching_ = true;
        searchAt_ = 0;
        for (int who = 0; who < 2; ++who) {
            found_[who] = {};
            ambiguous_[who] = false;
        }
    }
}

WellFed::Stats WellFed::stats(Ped p) {
    Stats s;
    const uint64_t a[3] = {p.a, p.b, 0};
    s.health = int(int32_t(call1(GET_ENTITY_HEALTH, a, 2)));
    s.maxHealth = int(int32_t(call1(GET_PED_MAX_HEALTH, a, 2)));
    s.stamina = callFloat(GET_PED_STAMINA, a, 2);
    s.maxStamina = callFloat(GET_PED_MAX_STAMINA, a, 2);
    if (call1(IS_SPECIAL_ABILITY_ENABLED, a, 3) & 0xFF) s.focus = callFloat(GET_SPECIAL_ABILITY_METER, a, 3);
    if (engine_ == 1) {
        const uintptr_t ped = pedPointer(p);
        uintptr_t addr = 0;
        if (ped) {
            s.flags = boostFlags(ped);
            if (healthRechargeAddr(ped, addr)) readFloat(addr, s.healthRecharge);
        }
    }
    return s;
}

void WellFed::logStats(const char* when, const Stats& s) {
    char boosts[48] = "unknown";
    if (s.flags >= 0)
        std::snprintf(boosts, sizeof boosts, "health %s, stamina %s, Focus %s", s.flags & 1 ? "on" : "off",
                      s.flags & 2 ? "on" : "off", s.flags & 4 ? "on" : "off");
    say("Well Fed: %s: health %d/%d, stamina %.1f/%.1f, Focus %.2f, health regeneration x%.2f; boosts %s", when,
        s.health, s.maxHealth, double(s.stamina), double(s.maxStamina), double(s.focus), double(s.healthRecharge),
        boosts);
}

// ---- engine reads

bool WellFed::verifyEngine() {
    if (!h_.titleBase || !h_.read || !h_.callWin64) {
        say("Well Fed: no title code access: buffs on load and respawn only");
        return false;
    }
    for (const Fn& f : kAll) {
        uint8_t got[8];
        if (!h_.read(h_.titleBase + f.rva, got, 8) || std::memcmp(got, f.head, 8) != 0) {
            say("Well Fed: title code at +0x%07zX isn't game build 1.0.2.1's: buffs on load and respawn only",
                size_t(f.rva));
            return false;
        }
    }
    say("Well Fed: game build 1.0.2.1 code found: buffs kept on, no hunger, Focus kept outside combat");
    return true;
}

uint64_t WellFed::win64(uintptr_t rva, const uint64_t* args, size_t argc, bool& ok) {
    uint64_t rax = 0;
    ok = ok && h_.callWin64(h_.titleBase + rva, args, argc, &rax);
    return ok ? rax : 0;
}

uintptr_t WellFed::pedPointer(Ped p) {
    alignas(16) uint64_t handle[2] = {p.a, p.b};
    const uint64_t arg = reinterpret_cast<uintptr_t>(handle);
    bool ok = true;
    return uintptr_t(win64(kPedFromHandle.rva, &arg, 1, ok));
}

int WellFed::boostFlags(uintptr_t ped) {
    bool ok = true;
    int flags = 0;
    const uint64_t a0[2] = {ped, kHealthBoostFlag};
    if (win64(kHasStatusFlag.rva, a0, 2, ok) & 0xFF) flags |= 1 << kHealth;

    auto listHas = [&](uintptr_t list, uint32_t type) {
        uint32_t count = 0;
        uint64_t data = 0;
        if (!h_.read(list + 4, &count, 4) || !h_.read(list + 8, &data, 8)) {
            ok = false;
            return false;
        }
        if (!count || !data) return false;
        const uint64_t a[3] = {count, data, type};
        return (win64(kListHas.rva, a, 3, ok) & 0xFF) != 0;
    };

    uint32_t id = 0;
    if (!h_.read(ped + 0x9C, &id, 4)) return -1;
    const uint64_t aId = id;
    const uintptr_t stamina = uintptr_t(win64(kStaminaComp.rva, &aId, 1, ok));
    if (stamina && listHas(stamina + 0x18, kStaminaModifier)) flags |= 1 << kStamina;

    const uint64_t aPed = ped;
    const uintptr_t ability = uintptr_t(win64(kAbilityComp.rva, &aPed, 1, ok));
    if (ability) {
        uint64_t s[2] = {0, 0};
        if (!h_.read(ability + 0x70, s, 16)) return -1;
        const uint64_t a[3] = {s[0], s[1], kFocusSlot};
        const uintptr_t slot = uintptr_t(win64(kAbilitySlot.rva, a, 3, ok));
        if (slot) {
            const uint64_t aSlot = slot;
            const uintptr_t list = uintptr_t(win64(kSlotModifiers.rva, &aSlot, 1, ok));
            if (list && listHas(list, kFocusModifier)) flags |= 1 << kFocus;
        }
    }
    return ok ? flags : -1;
}

bool WellFed::healthRechargeAddr(uintptr_t ped, uintptr_t& addr) {
    uint32_t id = 0;
    if (!h_.read(ped + 0x9C, &id, 4)) return false;
    bool ok = true;
    const uint64_t aId = id;
    const uintptr_t comp = uintptr_t(win64(kHealthComp.rva, &aId, 1, ok));
    uint64_t obj = 0;
    if (!comp || !h_.read(comp + 0x20, &obj, 8) || !obj) return false;
    addr = uintptr_t(obj + 0x7C);
    return true;
}

bool WellFed::readFloat(uintptr_t addr, float& out) { return h_.read(addr, &out, 4); }

}  // namespace wellfed
