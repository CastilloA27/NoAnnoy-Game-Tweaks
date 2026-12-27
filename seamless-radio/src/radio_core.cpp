#include "radio_core.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace radio {
namespace {

// Title build 1.0.2.1 native ids (ragetools/vi-natives; argument cells in brackets).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;                 // [0] -> Ped
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;              // [0] -> int
constexpr uint64_t IS_PLAYER_PLAYING = 0x93551A734004CA67ull;             // [1] -> BOOL
constexpr uint64_t IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2ull;           // [0] -> BOOL
constexpr uint64_t IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0ull;  // [0] -> BOOL
constexpr uint64_t GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FEull;      // [3] ped, BOOL -> Vehicle, from opening the door
constexpr uint64_t IS_PED_SITTING_IN_ANY_VEHICLE = 0x124601077D955A79ull; // [2] ped -> BOOL
constexpr uint64_t GET_IS_VEHICLE_ENGINE_RUNNING = 0xD33613CFE552CF8Aull; // [2] vehicle -> BOOL
constexpr uint64_t GET_DRIVER_OF_VEHICLE = 0x9C8175D8D69C4A3Eull;         // [2] vehicle -> Ped [2]
constexpr uint64_t IS_SCREEN_FADED_IN = 0x0430B50DC8065BD9ull;            // [0] -> BOOL
constexpr uint64_t TURN_ENTITY_RADIO_ON = 0x31B01D2DA84EFE7Bull;          // [3] entity, BOOL -> BOOL
constexpr uint64_t TURN_ENTITY_RADIO_OFF = 0xE762788D92177600ull;         // [3] entity, BOOL -> BOOL

// Title functions (RVA, first bytes), checked once before any is used.
struct Fn { uintptr_t rva; uint8_t head[12]; };
constexpr Fn kHasRadio = {0x5123680, {}};  // (CVehicle*) -> bool; not checked: the front end hooks it, checked, before boot
constexpr Fn kWearing = {0x43DD7F0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x35, 0x3C, 0x96, 0x77, 0x06}};   // () -> bool
constexpr Fn kFlags = {0x19770A0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x83, 0xFA, 0x03, 0x74}};     // (uint32_t* out, source, bool)
constexpr Fn kRoute = {0x1977810, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}};     // (entity, route*) -> bool
constexpr Fn kBroadcast = {0x246FB50, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}}; // (route*, Retune*)
constexpr Fn kEmitter = {0x183B4C0, {0x48, 0x85, 0xC9, 0x74, 0x3F, 0x0F, 0xB6, 0x41, 0x30, 0x49, 0x89, 0xC8}};   // (entity) -> emitter
constexpr Fn kSend = {0x173BD90, {0x48, 0x83, 0xEC, 0x38, 0x4C, 0x8B, 0x4A, 0x10, 0x48, 0x8D, 0x44, 0x24}};      // (emitter, Retune*, bool)
constexpr Fn kAll[] = {kWearing, kFlags, kRoute, kBroadcast, kEmitter, kSend};

constexpr uintptr_t kPlayerPed = 0xAB56E38, kPlayerVehicle = 0xAB760C8, kManager = 0xAB5CDF8;
constexpr uintptr_t kStations = 0x40, kStationCount = 0x840;                       // of the manager
constexpr uintptr_t kEmitterStation = 0x1C0, kEmitterOn = 0x3D7;                   // of an emitter
constexpr uintptr_t kStationSettings = 0x360, kSettingsHash = 0x08;
constexpr uint32_t kRadioOff = 0x077E9145u;  // 0x48548C26 is On Demand, a station like the others
constexpr int kSource = 8;  // the player's own choice, as the radio wheel's

struct Retune { uint64_t station; int32_t slot; uint32_t flags; int32_t source; uint8_t first, second, pad[2]; };
static_assert(sizeof(Retune) == 0x18, "layout");

}  // namespace

void Radio::say(const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (h_.log) h_.log(buf);
}

uint64_t Radio::native(uint64_t id, const uint64_t* args, size_t argc) {
    uint64_t r[2] = {0, 0};
    return h_.call(id, args, argc, r, 2) ? r[0] : 0;
}

uint64_t Radio::win64(uintptr_t rva, const uint64_t* args, size_t argc, bool& ok) {
    uint64_t rax = 0;
    if (engine_ != 1) return ok = false;
    ok = h_.callWin64(h_.titleBase + rva, args, argc, &rax);
    if (!ok && ++faults_ >= 3) {
        engine_ = 0;
        say("Seamless Radio: title calls keep failing (+0x%zX): switched off for this session", size_t(rva));
    }
    return ok ? rax : 0;
}

bool Radio::verify() {
    if (!h_.titleBase) {
        say("Seamless Radio: this isn't game build 1.0.2.1: it stays off");
        return false;
    }
    for (const Fn& f : kAll) {
        uint8_t got[sizeof f.head];
        if (h_.read(h_.titleBase + f.rva, got, sizeof got) && !std::memcmp(got, f.head, sizeof got)) continue;
        say("Seamless Radio: title code at +0x%07zX isn't what it should be: it stays off", size_t(f.rva));
        return false;
    }
    say("Seamless Radio: game build 1.0.2.1 code found");
    return true;
}

// Cars and earbuds play the manager's own station objects, so the same object is the same moment of the same song.
bool Radio::shared(uintptr_t station) {
    uint64_t manager = 0, list[256];
    int32_t count = 0;
    if (!station || !h_.read(h_.titleBase + kManager, &manager, 8) || !manager ||
        !h_.read(uintptr_t(manager) + kStationCount, &count, 4) || count <= 0 || count > 256 ||
        !h_.read(uintptr_t(manager) + kStations, list, size_t(count) * 8))
        return false;
    for (int i = 0; i < count; ++i)
        if (list[i] == station) return true;
    return false;
}

Radio::Set Radio::look(uintptr_t entity) {
    Set s;
    const uint64_t a = entity;
    bool ok = true;
    s.emitter = entity ? uintptr_t(win64(kEmitter.rva, &a, 1, ok)) : 0;
    uint64_t station = 0, settings = 0;
    uint8_t on = 0;
    if (!s.emitter || !h_.read(s.emitter + kEmitterStation, &station, 8) || !h_.read(s.emitter + kEmitterOn, &on, 1)) return s;
    s.on = on != 0;
    if (station && h_.read(uintptr_t(station) + kStationSettings, &settings, 8) && settings)
        h_.read(uintptr_t(settings) + kSettingsHash, &s.hash, 4);
    if (s.hash && s.hash != kRadioOff && shared(uintptr_t(station))) s.station = uintptr_t(station);
    return s;
}

bool Radio::retune(uintptr_t entity, uintptr_t emitter, uintptr_t station) {
    alignas(16) uint64_t route[2] = {0, 0};
    uint32_t flags = 0;
    bool ok = true;
    const uint64_t f[3] = {reinterpret_cast<uintptr_t>(&flags), kSource, 0};
    win64(kFlags.rva, f, 3, ok);
    if (!ok) return false;
    Retune r{station, -1, flags, kSource, 0, 0, {0, 0}};
    const uint64_t q[2] = {entity, reinterpret_cast<uintptr_t>(route)};
    const bool routed = win64(kRoute.rva, q, 2, ok) & 0xFF;
    if (!ok) return false;
    if (routed) {
        const uint64_t b[2] = {reinterpret_cast<uintptr_t>(route), reinterpret_cast<uintptr_t>(&r)};
        win64(kBroadcast.rva, b, 2, ok);
    } else {
        r.first = 1;
        const uint64_t s[3] = {emitter, reinterpret_cast<uintptr_t>(&r), 0};
        win64(kSend.rva, s, 3, ok);
    }
    return ok;
}

void Radio::forget() {
    cut_ = cut_ || (passenger_ && ride_.station);
    ears_ = car_ = {};
    toCar_ = toEars_ = {};
    wasUsing_ = wasSeated_ = wasRunning_ = wearing_ = bridging_ = false;
}

void Radio::begin(Handover& h, const Heard& what, double now, const char* where) {
    h = {};
    if (!what.station || now - what.at > kFresh) return;
    h.active = true;
    h.what = what;
    h.since = now;
    say("Seamless Radio: station %08X to %s", what.hash, where);
}

void Radio::work(Handover& h, uintptr_t entity, const uint64_t handle[2], bool mayPlay, double now, const char* where) {
    if (now - h.since > kGiveUp) {
        say("Seamless Radio: %s didn't take over within %.0f s: left as it is", where, kGiveUp);
        h.active = false;
        return;
    }
    const Set s = look(entity);
    if (!s.emitter) return;
    const bool right = s.station == h.what.station;
    if (right && s.on) {
        if (h.playing < 0) h.playing = now;
        if (h.good < 0 || !mayPlay) h.good = now;
        if (now - h.good < kSettled) return;
        say("Seamless Radio: %s took over after %.2f s (%.2f s since the last one stopped), tuned %d times", where,
            h.playing - h.since, h.playing - h.what.at, h.tunes);
        h.active = false;
        return;
    }
    if (h.good >= 0 && mayPlay && s.on) {  // it was playing, and now another station is: the player's choice
        h.active = false;
        return;
    }
    h.good = -1;
    if (now < h.next) return;
    h.next = now + kRetry;
    if (!right) {
        ++h.tunes;
        retune(entity, s.emitter, h.what.station);
    }
    if (mayPlay && !s.on) {
        const uint64_t a[3] = {handle[0], handle[1], 1};
        native(TURN_ENTITY_RADIO_ON, a, 3);
    }
}

// In a car the title silences the earbuds when the car's radio takes over, but it didn't see that if they were kept on
// until then. Of two stations the one chosen last stays, in the car.
void Radio::onlyOne(uintptr_t carAt, uintptr_t pedAt, double now) {
    const Set s[2] = {look(carAt), look(pedAt)};
    for (int i = 0; i < 2; ++i)
        if (s[i].station != heard_[i]) heard_[i] = s[i].station, changed_[i] = now;
    if (!s[0].on || !s[1].on) {
        both_ = -1;
        return;
    }
    if (both_ < 0) both_ = now;
    if (now - both_ < .3) return;  // the title does it by itself, normally
    both_ = -1;
    if (s[1].station && s[1].station != s[0].station && changed_[1] > changed_[0]) retune(carAt, s[0].emitter, s[1].station);
    const uint64_t a[3] = {ped_[0], ped_[1], 1};
    native(TURN_ENTITY_RADIO_OFF, a, 3);
    say("Seamless Radio: car and earbuds both played: only the car now (station %08X, earbuds %08X)", s[0].hash, s[1].hash);
}

void Radio::tick(double now, bool ready) {
    if (!ready) return forget();
    if (engine_ < 0) engine_ = verify() ? 1 : 0;
    if (engine_ != 1) return;

    uint64_t ped[2] = {0, 0}, car[2] = {0, 0};
    h_.call(PLAYER_PED_ID, nullptr, 0, ped, 2);
    if (ped[0] != ped_[0] || ped[1] != ped_[1]) {
        forget();
        ride_ = {}, passenger_ = cut_ = false, outAt_ = -1;
        ped_[0] = ped[0], ped_[1] = ped[1];
    }
    const uint64_t player = uint32_t(native(GET_PLAYER_INDEX));
    if (!ped[0] || !flag(IS_PLAYER_PLAYING, &player, 1) || flag(IS_CUTSCENE_PLAYING) ||
        flag(IS_PLAYER_SWITCH_IN_PROGRESS))
        return forget();  // the story has the radio

    const uint64_t u[3] = {ped[0], ped[1], 0};
    h_.call(GET_VEHICLE_PED_IS_USING, u, 3, car, 2);
    const bool using_ = car[0] != 0, seated = using_ && flag(IS_PED_SITTING_IN_ANY_VEHICLE, ped, 2);
    uint64_t pedAt = 0, carAt = 0;
    h_.read(h_.titleBase + kPlayerPed, &pedAt, 8);
    if (using_) h_.read(h_.titleBase + kPlayerVehicle, &carAt, 8);
    bool ok = true;
    wearing_ = win64(kWearing.rva, nullptr, 0, ok) & 0xFF;
    // Asked with a stand-in for the vehicle, of which the title only reads the id: the front end's own answer is for the
    // real one.
    alignas(16) uint8_t standIn[0xA0] = {};
    const uint64_t asked = reinterpret_cast<uintptr_t>(standIn);
    const bool hasRadio = carAt && h_.read(uintptr_t(carAt) + 0x9C, standIn + 0x9C, 4) && (win64(kHasRadio.rva, &asked, 1, ok) & 0xFF) &&
                          !(set.keepEars && wearing_);
    // Ready to play: its engine runs, or its radio is on already.
    const bool running = seated && (flag(GET_IS_VEHICLE_ENGINE_RUNNING, car, 2) || (hasRadio && look(uintptr_t(carAt)).on));
    if (engine_ != 1) return forget();
    const int state = using_ | seated << 1 | hasRadio << 2 | wearing_ << 3;
    if (state != state_) {
        state_ = state;
        say("Seamless Radio: %s, headphones %s", !using_ ? "on foot" : !seated ? "at the door" : hasRadio ? "in a car with a radio" : "in a vehicle without a radio",
            wearing_ ? "on" : "off");
    }

    if (set.keepEars && wearing_ && seated) {  // bikes work like this anyway: the title gives their radio's place to the earbuds
        const Set s = look(uintptr_t(carAt));
        const uint64_t a[3] = {car[0], car[1], 1};
        if (s.on) native(TURN_ENTITY_RADIO_OFF, a, 3);
    }

    const bool shown = flag(IS_SCREEN_FADED_IN);
    if (seated) {
        uint64_t driver[2] = {0, 0};
        h_.call(GET_DRIVER_OF_VEHICLE, car, 2, driver, 2);
        passenger_ = driver[0] && driver[0] != ped[0];
        if (!passenger_ && shown) ride_ = {}, cut_ = false;
        if (passenger_ && !shown && ride_.station) cut_ = true;
        outAt_ = -1;
    }

    // What is playing, kept fresh for the moment of a handover.
    if (!using_ && wearing_ && !toEars_.active) {
        const Set s = look(uintptr_t(pedAt));
        if (s.on && s.station) ears_ = {s.station, s.hash, now};
        else if (now - ears_.at > kSwitchedOff) ears_ = {};
    }
    if (seated && hasRadio && !toCar_.active) {
        const Set s = look(uintptr_t(carAt));
        if (s.on && s.station) {
            car_ = {s.station, s.hash, now};
            if (passenger_ && shown) ride_ = car_;
        }
        else if (s.emitter && now - car_.at > kSwitchedOff) {
            car_ = {};  // switched off, not just the engine on the way out
            if (shown && !cut_) ride_ = {};
        }
    }

    if (using_ && !wasUsing_) {
        toEars_ = {};
        ride_ = wearing_ && now - ears_.at <= kFresh ? ears_ : Heard{};
        passenger_ = cut_ = false;
        if (set.toCar) begin(toCar_, ears_, now, "the car");
        ears_ = {};
    }
    if (!seated && wasSeated_) {
        toCar_ = {};
        if (set.toEars) begin(toEars_, car_, now, "the earbuds");
        car_ = {};
    }
    if (!using_) toCar_ = {};
    if (!using_ && ride_.station) {  // out: handed over just now, or put down somewhere else after a skip
        if (outAt_ < 0) outAt_ = now;
        const bool playing = look(uintptr_t(pedAt)).on;
        if (!cut_ || playing || toEars_.active || !set.toEars || now - outAt_ > kGiveUp) ride_ = {}, passenger_ = cut_ = false;
        else if (shown && wearing_) {
            ride_.at = now;
            begin(toEars_, ride_, now, "the earbuds, after a skipped ride");
            ride_ = {}, passenger_ = cut_ = false;
        }
    }
    wasUsing_ = using_, wasSeated_ = seated;

    if (toCar_.active) {
        if (seated && !hasRadio) toCar_ = {};  // a bicycle, or the earbuds staying in: nothing changes hands
        else if (hasRadio) {
            if (running && !wasRunning_) toCar_.next = now;  // now, not at the next try
            if (wearing_ && !running) toCar_.since = now;  // the headphones play on for as long as it takes
            work(toCar_, uintptr_t(carAt), car, seated && (running || !wearing_), now, "the car");
        }
    }
    wasRunning_ = running;
    if (set.toCar && running && hasRadio && !toCar_.active) onlyOne(uintptr_t(carAt), uintptr_t(pedAt), now);
    else both_ = -1;
    bridging_ = wearing_ && ((toCar_.active && hasRadio && !running) || (toEars_.active && using_ && !seated));
    if (toEars_.active && wearing_) work(toEars_, uintptr_t(pedAt), ped, true, now, "the earbuds");
    else if (toEars_.active && now - toEars_.since > kGiveUp) toEars_ = {};  // no earbuds on
}

}  // namespace radio
