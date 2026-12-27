// The raid guard against a mocked native layer.
#include <cassert>
#include <cstdio>
#include <vector>

#include "raid_core.h"

namespace {

struct World {
    bool ped = true, playing = true, inCompound = false, threadsReadable = true, namesReadable = true;
    std::vector<uint32_t> threads = {0x11111111u};
    int wanted = 0, maxWanted = 5;
    bool ignoreWanted = false, capUnreadable = false, refuses = false;
    int clears = 0, iter = 0;
} w;

bool call(uint64_t id, const uint64_t* a, size_t n, uint64_t* r, size_t rc) {
    auto put = [&](uint64_t v) { if (r && rc) r[0] = v; };
    switch (id) {
        case 0x6471F11FF69D8A77ull: if (r) { r[0] = w.ped ? 7 : 0; r[1] = 0; } break;
        case 0x26A8372BB81C7A4Full: put(0); break;
        case 0x93551A734004CA67ull: assert(n == 1); put(w.playing); break;
        case 0xF6740262543ACD06ull: assert(n == 2 && a[0] == 7); put(uint32_t(w.wanted)); break;
        case 0x6D738559B1B46693ull: assert(n == 2); w.wanted = 0; ++w.clears; break;
        case 0x1D4867B52FB3052Eull: if (w.capUnreadable) return false; put(uint32_t(w.maxWanted)); break;
        case 0x11DC91E6D75B42D3ull: assert(n == 1); if (w.refuses) return false; w.maxWanted = int(a[0]); break;
        case 0xC6E004E4798B2EC7ull: assert(n == 3 && a[0] == 7); w.ignoreWanted = a[2] != 0; break;
        case 0x9F09554B2B2A8CCDull: put(w.inCompound); break;
        case 0x232797B2C6C7D147ull: w.iter = 0; break;
        case 0x817C8283C31C04E9ull:
            put(w.threadsReadable && w.iter < int(w.threads.size()) ? uint64_t(100 + w.iter++) : 0);
            break;
        case 0xCA4D7C2F8DB34762ull: assert(n == 1); put(w.namesReadable ? w.threads[a[0] - 100] : 0); break;
        default: std::printf("unexpected native %llx\n", (unsigned long long)id); assert(false);
    }
    return true;
}

void log(const char* s) { std::printf("  log: %s\n", s); }
int notes = 0;
void notify(const char*) { ++notes; }

constexpr uint32_t kJunkyard = 0x8E304CE4u;  // compoundm7junkyard

}  // namespace

int main() {
    assert(nrc::isCompoundScript(kJunkyard));
    assert(!nrc::isCompoundScript(0x36E7F7BDu));  // the library itself isn't an activity
    nrc::RaidGuard g({call, log, notify});
    double t = 0;
    auto run = [&](double secs) { for (double end = t + secs; t < end; t += 1.0 / 30) g.tick(t); };

    // Outside: nothing happens, crimes give stars as usual.
    run(1);
    assert(!g.armed() && w.maxWanted == 5);

    // Area flag without a compound program running: stays vanilla.
    w.inCompound = true;
    run(1);
    assert(!g.armed());

    // The hideout's program runs and the player is in its area: holds.
    w.threads.push_back(kJunkyard);
    run(1);
    assert(g.armed() && w.ignoreWanted && w.maxWanted == 0 && notes == 0);  // no toast unless asked for
    w.wanted = 2;  // the gang calls it in
    run(0.1);
    assert(w.wanted == 0 && w.clears == 1);

    // Leaving: keeps holding through the grace period, then gives everything back.
    w.inCompound = false;
    run(nrc::RaidGuard::kGrace - 1);
    assert(g.armed());
    run(2);
    assert(!g.armed() && !w.ignoreWanted && w.maxWanted == 5);
    w.wanted = 1;
    run(1);
    assert(w.wanted == 1);  // outside, stars stick

    // Arriving with stars: vanilla until they are gone.
    w.inCompound = true;
    run(1);
    assert(!g.armed());
    w.wanted = 0;
    g.setNotify(true);
    run(1);
    assert(g.armed() && notes == 1);
    g.setNotify(false);

    // Wasted inside: lets go at once.
    w.playing = false;
    run(0.5);
    assert(!g.armed() && w.maxWanted == 5);
    w.playing = true;
    run(1);
    assert(g.armed());

    // Switched off in the menu: lets go; another cap set meanwhile is left alone.
    w.maxWanted = 3;  // e.g. a mission set its own cap while we held 0... then we set 0 again
    run(1);
    assert(w.maxWanted == 0);
    g.setEnabled(false);
    run(0.1);
    assert(!g.armed() && w.maxWanted == 3 && !w.ignoreWanted);  // the mission's cap, not the one before it
    // The cap was 0 already (another mod's): it stays 0, unless that mod gives it back during the raid.
    w.maxWanted = 0;
    g.setEnabled(true);
    run(1);
    assert(g.armed());
    g.release("test");
    assert(w.maxWanted == 0);
    run(1);
    assert(g.armed());
    w.maxWanted = 5;
    run(1);
    assert(w.maxWanted == 0);
    g.release("test");
    assert(w.maxWanted == 5);
    // The title doesn't answer: never left at 0.
    w.capUnreadable = true;
    run(1);
    assert(g.armed() && w.maxWanted == 0);
    g.release("test");
    assert(w.maxWanted == 5);
    w.capUnreadable = false;
    run(1);
    assert(g.armed());
    w.maxWanted = 4;  // someone else's cap after our last re-assert
    g.release("test");
    assert(w.maxWanted == 4);

    // Threads listed but none named (ids the name lookup doesn't know): the area flag alone decides.
    w.namesReadable = false;
    w.inCompound = false;
    run(nrc::RaidGuard::kGrace + 1);
    assert(!g.armed());
    w.threads = {0x11111111u};  // no compound program in the list, yet it can't be read
    w.inCompound = true;
    run(1);
    assert(g.armed());
    w.namesReadable = true;
    w.inCompound = false;
    run(nrc::RaidGuard::kGrace + 1);
    assert(!g.armed());
    w.inCompound = true;
    run(1);
    assert(!g.armed());  // readable again and no compound program: vanilla

    // Thread list unreadable: the area flag alone decides.
    w.threadsReadable = false;
    w.inCompound = false;
    run(nrc::RaidGuard::kGrace + 1);
    w.inCompound = true;
    run(1);
    assert(g.armed());

    // No player ped (loading): lets go.
    w.ped = false;
    run(0.1);
    assert(!g.armed());

    {   // the title refuses the restore: tried until it takes it, also when switched off
        w = {}; w.threads = {kJunkyard}; w.inCompound = true;
        nrc::RaidGuard r({call, log, notify});
        for (int i = 0; i < 90; ++i) r.tick(i / 30.);
        assert(r.armed() && w.maxWanted == 0);
        w.refuses = true; w.inCompound = false;
        for (int i = 90; i < 1200; ++i) r.tick(i / 30.);
        assert(!r.armed() && w.maxWanted == 0);
        w.refuses = false; r.tick(41); assert(w.maxWanted == 5);
    }
    std::printf("core_test: all checks passed\n");
    return 0;
}
