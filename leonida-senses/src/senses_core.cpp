#include "senses_core.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace senses {
namespace {

// Title build 1.0.2.1 native ids (ragetools/vi-natives; argument cells in brackets).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;                 // [0] -> Ped
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;              // [0] -> int
constexpr uint64_t IS_PLAYER_FREE_AIMING = 0xB41E31626C906982ull;         // [1] player -> BOOL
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
constexpr uint64_t IS_PED_SPRINTING = 0xD3F03E97A81BA832ull;              // [2] ped -> BOOL
constexpr uint64_t BLIP_ADD_FOR_COORDS = 0x09692FFDAAB262ACull;           // [3] style, Vector3 -> Blip
constexpr uint64_t BLIP_ADD_MODIFIER = 0x40E921D099D2C9B5ull;             // [2] blip, style
constexpr uint64_t SET_BLIP_SCALE = 0x84D05DA82C78BBE9ull;                // [2] blip, float
constexpr uint64_t GET_GROUND_Z_AND_NORMAL = 0x9CE61954D5D63565ull;       // [4] Vector3, float* z, Vector3* normal -> BOOL
constexpr uint64_t REMOVE_BLIP = 0xB8555AB50D3C3625ull;                   // [1] Blip*


constexpr uint32_t blipStyle(const char* s) {  // joaat
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
constexpr uint32_t kDot = blipStyle("blip_style_pickup_object");
constexpr uint32_t kDotColour[kKinds] = {0, blipStyle("blip_style_debug_green"), blipStyle("blip_style_debug_pink"),
                                         blipStyle("blip_style_debug_yellow"), blipStyle("blip_style_debug_red"),
                                         blipStyle("blip_style_debug_blue")};
static_assert(blipStyle("blip_style_debug_pink") == 0x9A7FB0BFu, "the hash");

// Title functions (RVA, first bytes), checked once before any is used.
struct Fn { uintptr_t rva; uint8_t head[12]; };
constexpr Fn kHighlight = {0xD0F070, {0x84, 0xD2, 0x75, 0x0F, 0xC5, 0xF0, 0x57, 0xC9, 0x41, 0xB8, 0xFF, 0xFF}};    // (entity, on, priority): a sweep of light over it
constexpr Fn kGlowColour = {0x35D52D0, {0xC5, 0xF8, 0x28, 0x01, 0xC5, 0xF8, 0x29, 0x05, 0x04, 0xDF, 0x57, 0x03}};   // (const float[4]): one for all of them
constexpr Fn kFindEffect = {0x28DFD70, {0x85, 0xC9, 0x74, 0x76, 0x44, 0x8B, 0x05, 0xAD, 0x63, 0x29, 0x08, 0x45}};    // (hash) -> its definition's holder
constexpr Fn kMixStart = {0x5DC890, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x89, 0xCE, 0xB9}};     // (hash, mix** slot, list*, bool)
constexpr Fn kMixStop = {0x14EA9B0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE}};     // (mix*, 0)
constexpr Fn kLootClass = {0x51D0BC0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x85, 0xC9}};    // (object) -> class
constexpr Fn kWeaponOf = {0x4FA4A90, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x08, 0x00}};     // (entity id) -> its weapon, if it is one
constexpr Fn kQuery = {0x2672220, {0x56, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x94, 0x24}};
constexpr Fn kPedFromHandle = {0x526E340, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}}; // (&Ped) -> CPed*
constexpr Fn kAbilityComp = {0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE9}};  // (CPed*) -> comp
constexpr Fn kAttachedTo = {0x4DE6230, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}};  // (entity id) -> parent
constexpr Fn kSpeed = {0xC4AB10, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20}};         // reads kSpeedAt
constexpr Fn kDead = {0x437550, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x40, 0xB6, 0x01, 0x48, 0x85}};           // (entity) -> bool
constexpr Fn kQuality = {0x2145500, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x31, 0xF6, 0x48, 0x85, 0xC9, 0x74, 0x22}};       // (CPed*) -> its quality record, animals only
constexpr Fn kHasTag = {0x4514930, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xCE, 0x89, 0xD1, 0xE8, 0xF2, 0xEA}};        // (tag, record) -> bool
constexpr Fn kSkeleton = {0x4E258A0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0xE8, 0x43, 0x00, 0x00}};      // (entity) -> its skeleton
constexpr Fn kAll[] = {kHighlight, kGlowColour, kFindEffect, kMixStart, kMixStop, kLootClass, kWeaponOf, kQuery, kPedFromHandle,
                       kAbilityComp, kAttachedTo, kSpeed, kDead, kQuality, kHasTag, kSkeleton};

constexpr uintptr_t kGlowColourAt = 0x6B531E0; // what kGlowColour sets
constexpr uintptr_t kPools = 0xABBE7C0;        // entity pools by type
constexpr uintptr_t kFocusTargets = 0x9E24F60; // what Focus may highlight: a component pool, entity id first
constexpr uint32_t kNoSlot = 0x1FFFF;
constexpr uint32_t kHuntable = 0xFD7CB6DF;     // the tag of animals that can be sold

// Skeleton: its transforms (rotation, place, scale: three float[4] each), first as stored, then along the entity's axes.
constexpr uintptr_t kBoneData = 0, kBoneCount = 0x1D8, kBonesAt = 0x30, kBoneStride = 0x30, kBonePlace = 0x10;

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
    markCount_ = bodyCount_ = 0;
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
        tint();
    }
    Entity self;
    if (!playing_ || !entityAt(pedAt_, self)) return clear(true);
    me_ = self.pos;
    focus(now, chord, key);

    const bool on = (set.outlines || set.markers || set.dots) && !fight_ && !driving_ && !cutscene_ && (now - focusSeen_ > kAfterFocus || (set.noTint && !active_[0]));
    if (!on) return clear(true);
    if (now >= nextScan_) {
        nextScan_ = now + kScan;
        scan(now);
    }
    mark();
}

// ---- Focus

// Exploring Focus's screen effect: layers for its glow, and two for the grey, each faded in and out by curves. Without
// the grey, those two layers' curves lead nowhere, on the way in, during and on the way out.
constexpr uint32_t kFocusEffect = 0x0CCBB65B, kLayers = 7, kGreyLayer = 2;  // and the one after it
constexpr uintptr_t kLayerCount = 0x28, kLayerList = 0x30, kLayerSize = 0x38, kCurveCount = 0x118, kCurveList = 0x120, kCurveSize = 0x80;
constexpr uintptr_t kLayerType = 0x08, kCurveTo = 0x24, kCurveLayer = 0x68;
void Senses::tint() {
    const uint64_t hash = kFocusEffect;
    bool ok = true;
    const uint64_t holder = win64(kFindEffect.rva, &hash, 1, ok);
    uint64_t def = 0, layers = 0, curves = 0;
    uint32_t id = 0, count = 0, most = 0, type[2] = {0, 0};
    if (!ok || !holder || !h_.read(uintptr_t(holder), &def, 8) || !def || !h_.read(uintptr_t(def), &id, 4) || id != kFocusEffect ||
        !h_.read(uintptr_t(def) + kLayerCount, &count, 4) || count != kLayers || !h_.read(uintptr_t(def) + kLayerList, &layers, 8) || !layers ||
        !h_.read(uintptr_t(layers) + kGreyLayer * kLayerSize + kLayerType, &type[0], 4) || type[0] != 1 ||
        !h_.read(uintptr_t(layers) + (kGreyLayer + 1) * kLayerSize + kLayerType, &type[1], 4) || type[1] != 2 ||
        !h_.read(uintptr_t(def) + kCurveCount, &most, 4) || most > 32 || !h_.read(uintptr_t(def) + kCurveList, &curves, 8) || !curves)
        return;
    const float want = set.noTint ? 0.f : 1.f;
    for (uint32_t i = 0; i < most; ++i) {
        const uintptr_t c = uintptr_t(curves) + i * kCurveSize;
        uint32_t layer = 0;
        float to = 0;
        if (!h_.read(c + kCurveLayer, &layer, 4) || (layer != kGreyLayer && layer != kGreyLayer + 1) || !h_.read(c + kCurveTo, &to, 4) ||
            to == want || (to != 0.f && to != 1.f))
            continue;
        h_.write(c + kCurveTo, &want, 4);
    }
}

// Exploring Focus's sound, and what the title keeps in it.
constexpr uintptr_t kSound = 0xAAC19D0 + 2 * 8, kSoundVtable = 0x61DDE60, kSoundMix = 0x10, kSoundMixHash = 0x60;
void Senses::hush(Music want) {
    uint64_t sound = 0, vtable = 0, mix = 0, rax = 0;
    uint32_t hash = 0;
    if (engine_ != 1 || !h_.read(h_.titleBase + kSound, &sound, 8) || !sound || !h_.read(uintptr_t(sound), &vtable, 8) ||
        vtable != h_.titleBase + kSoundVtable || !h_.read(uintptr_t(sound) + kSoundMix, &mix, 8) || !h_.read(uintptr_t(sound) + kSoundMixHash, &hash, 4))
        return;
    if (want == kPlays && mix) {
        const uint64_t a[2] = {mix, 0}, none = 0;
        h_.write(uintptr_t(sound) + kSoundMix, &none, 8);
        h_.callWin64(h_.titleBase + kMixStop.rva, a, 2, &rax);
        if (!loggedMusic_) say("Leonida Senses: Focus's fade stopped: the music plays on");
        loggedMusic_ = true;
    }
    if (want == kFades && !mix && !fade_ && hash) {
        alignas(16) uint64_t list[2] = {0, 0};  // no changes to the mix, as the title starts it
        const uint64_t a[4] = {hash, reinterpret_cast<uintptr_t>(&fade_), reinterpret_cast<uintptr_t>(list), 1};
        h_.callWin64(h_.titleBase + kMixStart.rva, a, 4, &rax);
    } else if (want != kFades && fade_) {
        const uint64_t a[2] = {fade_, 0};
        fade_ = 0;
        h_.callWin64(h_.titleBase + kMixStop.rva, a, 2, &rax);
    }
}

void Senses::focus(double now, bool chord, bool key) {
    const bool was = active_[1];
    for (int s = 0; s < 2; ++s) {
        uint8_t f = 0;
        uint64_t vtable = 0;  // still the same thing? it is only looked up now and then
        if (ability_[s] && (!h_.read(ability_[s], &vtable, 8) || vtable != h_.titleBase + kAbilityVtable[s])) ability_[s] = 0;
        active_[s] = ability_[s] && h_.read(ability_[s] + kActiveFlags, &f, 1) && (f & 2);
        if (active_[s]) focusSeen_ = now;
    }

    // Sprinting. The title ends Focus for it; refused unless the player is ending it.
    const uint64_t ped[2] = {ped_.a, ped_.b};
    if (active_[1] && (sprintButton || flag(IS_PED_SPRINTING, ped, 2))) sprintAt_ = now;
    if (h_.keepFocus)
        __atomic_store_n(h_.keepFocus, uint64_t(set.sprint && active_[1] && now - sprintAt_ < .5 && !chord && !key && !focusButton && !aimButton && !driving_ && !cutscene_), __ATOMIC_RELAXED);

    // Speed. 0 is the title's own value: no override. Anything else but our 1 belongs to someone else.
    // Aiming in Focus is the other Focus: at the title's value until it starts, so it begins with its slow motion.
    // It can stay on once the weapon is lowered, so while it runs the button decides.
    // The title also calls exploring Focus "aiming", for its camera, so there it takes the button too.
    const bool full = set.fullSpeed && !fight_ && !(driving_ && set.slowDriving), slowAim = set.slowAiming && !driving_;
    const uint64_t player = active_[1] && aimButton && slowAim ? uint32_t(native(GET_PLAYER_INDEX)) : 0;
    if (aimButton) aimAt_ = now;
    const bool lowered = active_[0] && now - aimAt_ > .15;
    const bool aiming = slowAim && ((active_[0] && !lowered) || (active_[1] && aimButton && flag(IS_PLAYER_FREE_AIMING, &player, 1)));
    const bool fast[2] = {full && (!slowAim || (lowered && !aiming)), full && !aiming}, fastNow = full && !aiming;
    const bool on = active_[0] || active_[1];
    music_ = fastNow ? (set.focusMusic ? kPlays : kTitles) : set.slowMusic ? kPlays : on ? kFades : kTitles;
    for (int s = 0; s < 2; ++s) {
        const uintptr_t a = ability_[s];
        float v = 0;
        const float want = fast[s] ? 1.f : 0.f;
        if (!a || !h_.read(a + kSpeedOverride, &v, 4) || v == want || (v != 0.f && v != 1.f)) continue;
        h_.write(a + kSpeedOverride, &want, 4);
    }
    if ((active_[0] || active_[1]) && loggedSpeed_ != int(fastNow)) {
        loggedSpeed_ = int(fastNow);
        say("Leonida Senses: Focus at %s speed (%s)", fastNow ? "full" : "the game's slow", fight_ ? "fight" : driving_ ? "driving" : aiming ? "aiming" : "on foot");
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
        if (h_.keepFocus) __atomic_store_n(h_.keepFocus, uint64_t(0), __ATOMIC_RELAXED);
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

Senses::Target* Senses::offer(const Entity& e, Kind kind, float range) {
    if (!set.show[kind] || e.id == 0) return nullptr;
    const float d = dist(e.pos.x - me_.x, e.pos.y - me_.y, e.pos.z - me_.z);
    if (d > range) return nullptr;
    // Held, worn or carried by someone, or part of a vehicle.
    const uint64_t id = e.id;
    bool ok = true;
    const uint64_t parent = win64(kAttachedTo.rva, &id, 1, ok);
    uint8_t type = 0;
    if (!ok || (parent && (!h_.read(uintptr_t(parent) + 0x30, &type, 1) || type == 2 || type == 3))) return nullptr;
    Target* t = nullptr;
    for (int i = 0; i < count_ && !t; ++i)
        if (targets_[i].id == e.id) t = &targets_[i];
    if (t && t->seen) return t;  // loot comes first, so a lootable on Focus's list keeps its colour
    if (!t) {
        if (count_ == kMaxTargets) return nullptr;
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
    return t;
}

// Dead animals that can be sold, wherever they lie. Carried ones and ones in a vehicle are left out by offer().
int Senses::carcasses(float range) {
    uint64_t at = 0;
    Pool p;
    int found = 0;
    if (!set.show[kCarcasses] || !h_.read(h_.titleBase + kPools + 8 * 3, &at, 8) || !at || !h_.read(uintptr_t(at), &p, sizeof p) || !p.data || p.count > 4096)
        return 0;
    for (uint32_t i = 0; i < p.count && engine_ == 1; ++i) {
        uint32_t f = 0;
        Entity e;
        if (!h_.read(uintptr_t(p.flags) + 4 * i, &f, 4) || (f & p.mask) != p.mask || !entityAt(uintptr_t(p.data) + uintptr_t(i) * p.stride, e) ||
            e.type != 3 || e.at == pedAt_ || dist(e.pos.x - me_.x, e.pos.y - me_.y, e.pos.z - me_.z) > range)
            continue;
        const uint64_t ped = e.at;
        bool ok = true;
        if (!uint8_t(win64(kDead.rva, &ped, 1, ok)) || !ok) continue;
        const uint64_t tag[2] = {kHuntable, uint32_t(win64(kQuality.rva, &ped, 1, ok))};
        if (!ok || !tag[1] || !uint8_t(win64(kHasTag.rva, tag, 2, ok)) || !ok) continue;
        ++found;
        if (Target* t = offer(e, kCarcasses, range)) fit(e, *t);
    }
    return found;
}

// Which joints belong together is not asked: the nearest ones do. Limbs end thin: the closer to a tip, the thinner.
void Body::shape(const float (*joints)[3], int count, float width, float longest, Body& out) {
    constexpr int kMost = kMostParts + 1;
    int node[kMost], n = 0;
    const auto apart = [&](int a, int b) { return dist(joints[a][0] - joints[b][0], joints[a][1] - joints[b][1], joints[a][2] - joints[b][2]); };
    out.parts = 0;
    for (float space = longest * .03f;; space *= 1.25f) {  // no more joints than fit
        bool fits = true;
        n = 0;
        for (int i = 0; i < count && fits; ++i) {
            bool close = false;
            for (int k = 0; k < n && !close; ++k) close = apart(i, node[k]) < space;
            if (close) continue;
            if (n == kMost) fits = false;
            else node[n++] = i;
        }
        if (fits) break;
        if (!(space < 100)) return;
    }
    if (n < 2) return;
    int parent[kMost], sequence[kMost];
    float gap[kMost], path[kMost][kMost] = {};
    bool in[kMost] = {true};
    sequence[0] = 0, parent[0] = 0;
    for (int i = 1; i < n; ++i) gap[i] = apart(node[0], node[i]), parent[i] = 0;
    for (int step = 1; step < n; ++step) {
        int next = -1;
        for (int i = 1; i < n; ++i)
            if (!in[i] && (next < 0 || gap[i] < gap[next])) next = i;
        for (int k = 0; k < step; ++k) path[next][sequence[k]] = path[sequence[k]][next] = path[parent[next]][sequence[k]] + gap[next];
        in[next] = true, sequence[step] = next;
        for (int i = 1; i < n; ++i)
            if (const float d = in[i] ? 1e9f : apart(node[next], node[i]); d < gap[i] && !in[i]) gap[i] = d, parent[i] = next;
    }
    float radius[kMost];
    for (int i = 0; i < n; ++i) {
        // How far the farthest tip is, and the farthest another way: at a limb's end that is no way at all.
        int far = i;
        for (int k = 0; k < n; ++k)
            if (path[i][k] > path[i][far]) far = k;
        float other = 0;
        for (int k = 0; k < n; ++k)
            if (path[k][far] >= path[k][i] + path[i][far] - 1e-4f) other = std::fmax(other, path[i][k]);
        radius[i] = std::fmin(longest * .02f + .015f + other * .15f, std::fmax(width * .5f, .02f));
    }
    for (int k = 1; k < n; ++k) {
        const int ends[2] = {sequence[k], parent[sequence[k]]};
        for (int e = 0; e < 2; ++e) {
            std::memcpy(out.ends[out.parts * 2 + e], joints[node[ends[e]]], 12);
            out.ends[out.parts * 2 + e][3] = radius[ends[e]];
        }
        ++out.parts;
    }
}

// A body lies differently from its model, which stands: its shape and box come from its bones instead, the box turned the way it is tightest.
void Senses::fit(const Entity& e, Target& t) {
    t.fitted = false;
    const uint64_t ped = e.at;
    bool ok = true;
    const uint64_t skeleton = win64(kSkeleton.rva, &ped, 1, ok);
    uint64_t data = 0, model = 0;
    int32_t n = 0;
    float lo[3], hi[3];
    if (!ok || !skeleton || !h_.read(uintptr_t(skeleton) + kBoneData, &data, 8) || !data || !h_.read(uintptr_t(skeleton) + kBoneCount, &n, 4) ||
        n < 4 || n > kMaxBones || !h_.read(e.at + kModel, &model, 8) || !model || !h_.read(uintptr_t(model) + kModelMin, lo, sizeof lo) ||
        !h_.read(uintptr_t(model) + kModelMax, hi, sizeof hi))
        return;
    static float raw[kMaxBones][kBoneStride / 4];
    if (!h_.read(uintptr_t(data) + kBonesAt + size_t(n) * kBoneStride, raw, size_t(n) * kBoneStride)) return;
    Vec bone[kMaxBones];
    for (int i = 0; i < n; ++i) {
        const float* at = raw[i] + kBonePlace / 4;
        bone[i] = {at[0], at[1], at[2]};
        if (!(dist(at[0], at[1], at[2]) < 12)) return;
    }
    // Some skeletons have helper bones away from the body: only the largest group of neighbours counts.
    const float longest = std::fmax(hi[0] - lo[0], std::fmax(hi[1] - lo[1], hi[2] - lo[2])), link = longest * .2f;
    int16_t order[kMaxBones], from = 0, most = 0;
    bool taken[kMaxBones] = {};
    int filled = 0;
    for (int i = 0; i < n; ++i) {
        if (taken[i]) continue;
        const int start = filled;
        taken[i] = true, order[filled++] = int16_t(i);
        for (int k = start; k < filled; ++k)
            for (int j = 0; j < n; ++j) {
                const Vec &a = bone[order[k]], &b = bone[j];
                if (!taken[j] && dist(a.x - b.x, a.y - b.y, a.z - b.z) < link) taken[j] = true, order[filled++] = int16_t(j);
            }
        if (filled - start > most) from = int16_t(start), most = int16_t(filled - start);
    }
    static float joints[kMaxBones][3];
    for (int i = 0; i < most; ++i) {
        const Vec& b = bone[order[from + i]];
        joints[i][0] = b.x, joints[i][1] = b.y, joints[i][2] = b.z;
    }
    Body::shape(joints, most, hi[0] - lo[0], longest, t.body);
    if (!t.body.parts) return;
    float least = 1e9f;
    for (int turn = 0; turn < 18; ++turn) {
        const float c = std::cos(float(turn) * .0872665f), s = std::sin(float(turn) * .0872665f);
        float a[3] = {1e9f, 1e9f, 1e9f}, z[3] = {-1e9f, -1e9f, -1e9f};
        for (int i = 0; i < t.body.parts * 2; ++i) {
            const float* b = t.body.ends[i];
            const float at[3] = {b[0] * c + b[1] * s, b[1] * c - b[0] * s, b[2]};
            for (int k = 0; k < 3; ++k) a[k] = std::fmin(a[k], at[k] - b[3]), z[k] = std::fmax(z[k], at[k] + b[3]);
        }
        const float area = (z[0] - a[0]) * (z[1] - a[1]);
        if (area >= least) continue;
        least = area;
        t.turn[0] = c, t.turn[1] = s;
        std::memcpy(t.lo, a, sizeof a), std::memcpy(t.hi, z, sizeof z);
    }
    for (int i = 0; i < t.body.parts * 2; ++i) {
        float* b = t.body.ends[i];
        const float x = b[0], y = b[1];
        b[0] = x * t.turn[0] + y * t.turn[1], b[1] = y * t.turn[0] - x * t.turn[1];
    }
    t.fitted = true;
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
    if ((set.show[kUsable] || set.show[kWeapons]) && h_.read(h_.titleBase + kFocusTargets, &at, 8) && at && h_.read(uintptr_t(at), &p, sizeof p) &&
        p.data && p.count <= 4096 && p.stride >= 4) {
        for (uint32_t i = 0; i < p.count; ++i) {
            uint32_t f = 0, id = 0;
            Entity e;
            if (!h_.read(uintptr_t(p.flags) + 4 * i, &f, 4) || (f & p.mask) != p.mask ||
                !h_.read(uintptr_t(p.data) + uintptr_t(i) * p.stride, &id, 4) || !entityById(id, e) || e.type == 1 || e.type == 3)
                continue;
            ++listed;
            // A weapon the player dropped has a class of its own, and is only on this list.
            const uint64_t a = id;
            bool ok = true;
            if (e.type == 4 && win64(kWeaponOf.rva, &a, 1, ok)) offer(e, kWeapons, range);
            else if (ok) offer(e, kUsable, range < kUsableRange ? range : kUsableRange);
        }
    }

    const int dead = carcasses(range);

    for (int i = 0; i < count_;) {  // gone, taken or out of range
        if (targets_[i].seen) { ++i; continue; }
        outline(targets_[i], false);
        dropDot(targets_[i]);
        targets_[i] = targets_[--count_];
    }
    if (engine_ != 1) return;
    const bool draw = set.outlines && count_ > 0 && (!scene || (!set.sweepByKind && (set.style == kSweep || set.style == kSweepOutline)));
    if (draw) drawing(true);
    for (int i = 0; i < count_; ++i) outline(targets_[i], draw);
    if (!draw) drawing(false);
    syncDots();

    ++scans_;
    if ((count_ && !loggedFirst_) || scans_ % 1500 == 0) {
        loggedFirst_ = loggedFirst_ || count_;
        int by[kKinds] = {};
        for (int i = 0; i < count_; ++i) ++by[targets_[i].kind];
        say("Leonida Senses: showing %d (usable %d, cash %d, drugs %d, valuables %d, weapons %d, carcasses %d) of %d objects, %d on Focus's list, %d carcasses",
            count_, by[kUsable], by[kCash], by[kDrugs], by[kValuables], by[kWeapons], by[kCarcasses], objects, listed, dead);
    }
}

// ---- markers and minimap dots: loot only

int Senses::bodies(Body* out, int cap) const {
    const int n = bodyCount_ < cap ? bodyCount_ : cap;
    std::memcpy(out, bodies_, size_t(n) * sizeof(Body));
    return n;
}

int Senses::marks(Mark* out, int cap) const {
    const int n = markCount_ < cap ? markCount_ : cap;
    std::memcpy(out, marks_, size_t(n) * sizeof(Mark));
    return n;
}

// The ground under it: its height and slope, asked for once wherever it lies. The box of something soft, or lying on its
// side, reaches into the ground and past the thing itself.
void Senses::stand(Target& t, Mark& b) {
    float mid[3] = {b.at[0], b.at[1], b.at[2]};
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 3; ++j) mid[j] += b.axes[k][j] * (b.lo[k] + b.hi[k]) / 2;
    if (!t.asked || dist(t.stood.x - b.at[0], t.stood.y - b.at[1], t.stood.z - b.at[2]) > .03f) {
        t.asked = true, t.stood = {b.at[0], b.at[1], b.at[2]}, t.up = {0, 0, 1};
        alignas(16) float at[4] = {mid[0], mid[1], mid[2], 0}, z[4] = {}, n[4] = {};
        uint64_t a[4] = {0, 0, reinterpret_cast<uintptr_t>(z), reinterpret_cast<uintptr_t>(n)};
        std::memcpy(a, at, 16);
        t.onGround = flag(GET_GROUND_Z_AND_NORMAL, a, 4) && std::isfinite(z[0]);
        t.ground = z[0];
        if (t.onGround && n[2] > .6f && std::fabs(dist(n[0], n[1], n[2]) - 1) < .05f) t.up = {n[0], n[1], n[2]};
    }
    float lowest = 0, height = 0;
    for (int k = 0; k < 3; ++k) {
        b.up[k] = b.axes[k][0] * t.up.x + b.axes[k][1] * t.up.y + b.axes[k][2] * t.up.z;
        lowest += std::fmin(b.lo[k] * b.up[k], b.hi[k] * b.up[k]);
        height += (b.hi[k] - b.lo[k]) * std::fabs(b.up[k]);
    }
    const float ground = (mid[0] - b.at[0]) * t.up.x + (mid[1] - b.at[1]) * t.up.y + (t.ground - b.at[2]) * t.up.z;
    b.floor = std::fmin(std::fmax(t.onGround ? ground : lowest, lowest), lowest + std::fmin(.12f, height * .35f)) + std::fmin(.02f, height * .1f);
}

void Senses::mark() {
    const bool boxes = set.outlines && (set.style != kSweep || set.sweepByKind);
    for (int i = 0; i < count_ && markCount_ < kMaxMarks; ++i) {
        Target& t = targets_[i];
        Entity e;
        if (!entityById(t.id, e)) continue;
        uint64_t model = 0;
        float m[3][4];
        Mark& b = marks_[markCount_];
        if (boxes && h_.read(e.at + kModel, &model, 8) && model && h_.read(e.at + kMatrix, m, sizeof m) &&
            h_.read(uintptr_t(model) + kModelMin, b.lo, sizeof b.lo) && h_.read(uintptr_t(model) + kModelMax, b.hi, sizeof b.hi)) {
            bool ok = true;
            if (t.fitted) {
                std::memcpy(b.lo, t.lo, sizeof b.lo), std::memcpy(b.hi, t.hi, sizeof b.hi);
                for (int j = 0; j < 3; ++j) {
                    const float x = m[0][j], y = m[1][j];
                    m[0][j] = x * t.turn[0] + y * t.turn[1], m[1][j] = y * t.turn[0] - x * t.turn[1];
                }
            }
            b.body = -1;
            if (t.fitted && t.kind == kCarcasses && bodyCount_ < kMaxBodies) b.body = bodyCount_, bodies_[bodyCount_] = t.body;
            if (t.kind == kCarcasses)  // animals come in sizes: how much wider and taller than the model is beside the axes
                for (int k = 0; k < 3; ++k) {
                    const float size = 1 + m[k == 2 ? 2 : 1][3];
                    if (!(size > .1f && size < 5)) continue;
                    b.lo[k] *= size, b.hi[k] *= size;
                    for (int i = 0; b.body >= 0 && i < t.body.parts * 2; ++i) {
                        bodies_[b.body].ends[i][k] *= size;
                        if (k == 2) bodies_[b.body].ends[i][3] *= size;
                    }
                }
            for (int k = 0; k < 3; ++k) {
                ok = ok && b.hi[k] > b.lo[k] && b.hi[k] - b.lo[k] < 12;
                std::memcpy(b.axes[k], m[k], sizeof b.axes[k]);
            }
            b.at[0] = e.pos.x, b.at[1] = e.pos.y, b.at[2] = e.pos.z;
            b.alpha = 1 - .5f * t.dist, b.kind = t.kind, b.dot = false;
            const float size[3] = {b.hi[0] - b.lo[0], b.hi[1] - b.lo[1], b.hi[2] - b.lo[2]};
            int thin = 0, along = 0;
            for (int k = 1; k < 3; ++k) {
                if (size[k] < size[thin]) thin = k;
                if (size[k] > size[along]) along = k;
            }
            for (int k = 0; k < 3; ++k) {
                const float part = k == along ? .25f : .75f, most = k == along ? .2f : .12f;
                b.grow[k] = t.kind != kWeapons || k == thin || thin == along ? 0 : size[k] * part < most ? size[k] * part : most;
            }
            if (ok) stand(t, b), ++markCount_, bodyCount_ += b.body >= 0;
        }
        if (!set.markers || t.kind == kUsable || markCount_ == kMaxMarks) continue;
        Mark& d = marks_[markCount_++];
        d = {};
        d.at[0] = e.pos.x, d.at[1] = e.pos.y, d.at[2] = e.pos.z + .25f;
        d.alpha = 1 - .6f * t.dist, d.kind = t.kind, d.dot = true, d.body = -1;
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
    const int size = set.blipSize < 20 ? 20 : set.blipSize > 200 ? 200 : set.blipSize;
    const uint32_t colour = set.blipColour < kKinds ? set.blipColour : 0;
    const bool changed = size != blipSize_ || colour != blipColour_;
    blipSize_ = size, blipColour_ = colour;
    bool want[kMaxTargets];
    for (int i = 0; i < count_; ++i) {
        const Target& t = targets_[i];
        int nearer = 0;
        for (int k = 0; k < count_; ++k)
            nearer += targets_[k].kind != kUsable && (targets_[k].dist < t.dist || (targets_[k].dist == t.dist && k < i));
        want[i] = set.dots && t.kind != kUsable && nearer < set.blipMost;
        if (!want[i] || changed) dropDot(targets_[i]);
    }
    for (int i = 0; i < count_; ++i) {
        Target& t = targets_[i];
        if (!want[i] || t.dot) continue;
        alignas(16) const float at[4] = {t.pos.x, t.pos.y, t.pos.z, 0};
        uint64_t a[3] = {kDot, 0, 0};
        std::memcpy(a + 1, at, 16);
        t.dot = int32_t(native(BLIP_ADD_FOR_COORDS, a, 3));
        if (!t.dot) return;
        const uint64_t look[2] = {uint32_t(t.dot), kDotColour[colour ? colour : uint32_t(t.kind)]}, scale[2] = {uint32_t(t.dot), bits(float(size) / 100)};
        h_.call(BLIP_ADD_MODIFIER, look, 2, nullptr, 0);
        h_.call(SET_BLIP_SCALE, scale, 2, nullptr, 0);
    }
}

}  // namespace senses
