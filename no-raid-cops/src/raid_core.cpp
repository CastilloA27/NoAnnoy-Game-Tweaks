#include "raid_core.h"

#include <cstdarg>
#include <cstdio>

namespace nrc {
namespace {

// Title build 1.0.2.1 native ids (ragetools/vi-natives; arg cells in brackets, a Ped is two).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;                    // [0] -> Ped
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;                 // [0] -> int
constexpr uint64_t IS_PLAYER_PLAYING = 0x93551A734004CA67ull;                // [1] player -> BOOL
constexpr uint64_t GET_PLAYER_WANTED_LEVEL = 0xF6740262543ACD06ull;          // [2] ped -> int
constexpr uint64_t CLEAR_PLAYER_WANTED_LEVEL = 0x6D738559B1B46693ull;        // [2] ped
constexpr uint64_t GET_MAX_WANTED_LEVEL = 0x1D4867B52FB3052Eull;             // [0] -> int
constexpr uint64_t SET_MAX_WANTED_LEVEL = 0x11DC91E6D75B42D3ull;             // [1] level
// _SET_DISABLE_PLAYER_WANTED_LEVEL / _SET_WANTED_ACTION_IGNORED_FOR_PED: what missions call every frame to keep the
// player from gaining stars (bit 5 of the ped law component +0x14).
constexpr uint64_t SET_WANTED_ACTION_IGNORED = 0xC6E004E4798B2EC7ull;        // [3] ped, toggle
// Walks the compound records: true while one has script state bit 0, which the compound library sets when the local
// player enters the compound's main script area and clears when they leave it.
constexpr uint64_t IS_LOCAL_PLAYER_IN_ANY_COMPOUND = 0x9F09554B2B2A8CCDull;  // [0] -> BOOL
constexpr uint64_t SCRIPT_THREAD_ITERATOR_RESET = 0x232797B2C6C7D147ull;     // [0]
constexpr uint64_t SCRIPT_THREAD_ITERATOR_GET_NEXT = 0x817C8283C31C04E9ull;  // [0] -> thread id, 0 at the end
constexpr uint64_t GET_NAME_OF_SCRIPT_WITH_THIS_ID = 0xCA4D7C2F8DB34762ull;  // [1] thread id -> program hash

struct Entry {
    uint32_t hash;
    const char* name;
};
constexpr Entry kCompounds[] = {
#include "compound_scripts.inc"
};

}  // namespace

const char* compoundName(uint32_t hash) {
    for (const auto& e : kCompounds)
        if (e.hash == hash) return e.name;
    return nullptr;
}

bool isCompoundScript(uint32_t hash) {
    for (const auto& e : kCompounds)
        if (e.hash == hash) return true;
    return false;
}

uint64_t RaidGuard::call1(uint64_t id, const uint64_t* args, size_t argc) {
    uint64_t r[2] = {0, 0};
    return h_.call(id, args, argc, r, 2) ? r[0] : 0;
}

void RaidGuard::say(const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (h_.log) h_.log(buf);
}

RaidGuard::Ped RaidGuard::me() {
    uint64_t r[2] = {0, 0};
    Ped p;
    if (h_.call(PLAYER_PED_ID, nullptr, 0, r, 2)) p = {r[0], r[1]};
    return p;
}

bool RaidGuard::playing() {
    const uint64_t player = uint32_t(call1(GET_PLAYER_INDEX));
    return (call1(IS_PLAYER_PLAYING, &player, 1) & 0xFF) != 0;
}

int RaidGuard::wanted(Ped p) {
    const uint64_t a[2] = {p.a, p.b};
    return int(int32_t(call1(GET_PLAYER_WANTED_LEVEL, a, 2)));
}

bool RaidGuard::inCompound() { return (call1(IS_LOCAL_PLAYER_IN_ANY_COMPOUND) & 0xFF) != 0; }

uint32_t RaidGuard::runningCompound() {
    call1(SCRIPT_THREAD_ITERATOR_RESET);
    int threads = 0, named = 0;
    uint32_t found = 0;
    for (int i = 0; i < 1024 && !found; ++i) {
        const uint64_t id = uint32_t(call1(SCRIPT_THREAD_ITERATOR_GET_NEXT));
        if (!id) break;
        ++threads;
        const uint32_t hash = uint32_t(call1(GET_NAME_OF_SCRIPT_WITH_THIS_ID, &id, 1));
        if (hash) ++named;
        if (isCompoundScript(hash)) found = hash;
    }
    if (!threadListLogged_) {
        threadListLogged_ = true;
        say("No Raid Cops: first compound check: %d script threads listed, %d named", threads, named);
    }
    if (found) return found;
    if (named) return 0;
    // No thread named at all: the iterator (or its ids) doesn't answer from here. The area check alone decides.
    if (!threadListWarned_) {
        threadListWarned_ = true;
        say("No Raid Cops: the script thread list is empty from this thread; using the compound area check alone");
    }
    return 1;
}

bool RaidGuard::cap(int& level) {
    uint64_t r = 0;
    if (!h_.call(GET_MAX_WANTED_LEVEL, nullptr, 0, &r, 1)) return false;
    level = int(int32_t(r));
    return true;
}

void RaidGuard::arm(uint32_t script) {
    armed_ = true;
    script_ = script;
    if (!cap(savedMax_)) savedMax_ = -1;
    if (owed_) savedMax_ = owed_, owed_ = 0;  // the 0 read is still our own
    nextMax_ = 0;
    const char* name = script > 1 ? compoundName(script) : nullptr;
    if (script > 1)
        say("No Raid Cops: inside a compound (%s, 0x%08X): holding the wanted level at 0 (max was %d)",
            name ? name : "unnamed", script, savedMax_);
    else
        say("No Raid Cops: inside a compound area: holding the wanted level at 0 (max was %d)", savedMax_);
    if (notify_ && h_.notify) h_.notify("No Raid Cops: the police stay out of this raid");
}

void RaidGuard::hold(Ped p, double now) {
    const uint64_t on[3] = {p.a, p.b, 1};
    h_.call(SET_WANTED_ACTION_IGNORED, on, 3, nullptr, 0);
    if (wanted(p) > 0) {
        const uint64_t a[2] = {p.a, p.b};
        h_.call(CLEAR_PLAYER_WANTED_LEVEL, a, 2, nullptr, 0);
        say("No Raid Cops: wanted level raised during the raid: cleared");
    }
    if (now >= nextMax_) {
        nextMax_ = now + kMaxEvery;
        int level = 0;
        if (cap(level) && level > 0) savedMax_ = level;  // someone set another cap meanwhile: that is the one to give back
        const uint64_t zero = 0;
        h_.call(SET_MAX_WANTED_LEVEL, &zero, 1, nullptr, 0);
    }
}

void RaidGuard::disarm(Ped p, const char* why) {
    if (!armed_) return;
    armed_ = false;
    if (p.valid()) {
        const uint64_t off[3] = {p.a, p.b, 0};
        h_.call(SET_WANTED_ACTION_IGNORED, off, 3, nullptr, 0);
    }
    // Only undo our own 0: something that set another cap meanwhile keeps it.
    int now = 0;
    const bool known = cap(now);
    if (known && now == 0 && savedMax_ == 0) {
        say("No Raid Cops: released (%s); max wanted level was 0 before the raid and stays so", why);
    } else if (!known || now == 0) {
        const uint64_t level = uint64_t(savedMax_ > 0 ? savedMax_ : 5);
        if (!h_.call(SET_MAX_WANTED_LEVEL, &level, 1, nullptr, 0)) {
            if (!owed_) say("No Raid Cops: the max wanted level can't be given back yet (%s): trying again", why);
            owed_ = int(level);
            savedMax_ = -1, script_ = 0;
            return;
        }
        say("No Raid Cops: released (%s); max wanted level back to %d", why, int(level));
    } else {
        say("No Raid Cops: released (%s); max wanted level left at %d", why, now);
    }
    savedMax_ = -1;
    script_ = 0;
}

void RaidGuard::release(const char* why) {
    if (armed_) disarm(me(), why);
    inside_ = false;
    lastInside_ = -1e9;
}

void RaidGuard::tick(double now) {
    if (owed_ && !armed_) {
        int level = 0;
        const uint64_t back = uint64_t(owed_);
        if ((cap(level) && level != 0) || h_.call(SET_MAX_WANTED_LEVEL, &back, 1, nullptr, 0)) {
            say("No Raid Cops: max wanted level back to %d", level ? level : owed_);
            owed_ = 0;
        }
    }
    if (!enabled_) {
        if (armed_) release("switched off");
        return;
    }
    const Ped p = me();
    if (!p.valid()) {
        if (armed_) disarm(p, "no player ped");
        return;
    }
    const bool isPlaying = playing();
    if (now >= nextScan_) {
        nextScan_ = now + kScanEvery;
        uint32_t script = 0;
        inside_ = isPlaying && inCompound() && (script = runningCompound()) != 0;
        if (inside_) {
            lastInside_ = now;
            if (!armed_ && wanted(p) == 0) arm(script);  // arriving with stars stays vanilla
        }
    }
    if (!armed_) return;
    if (!isPlaying) return disarm(p, "player wasted or busted");
    if (!inside_ && now - lastInside_ > kGrace) return disarm(p, "left the compound");
    hold(p, now);
}

}  // namespace nrc
