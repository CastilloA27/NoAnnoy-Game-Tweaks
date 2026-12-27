// Offline check of Well Fed against a mocked native layer and mocked title code.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "wellfed_core.h"

namespace {

constexpr uintptr_t kBase = 0x7000000000ull;  // fake title base: only the function heads below are "mapped"

struct List {
    uint32_t capacity = 8, count = 0;
    uint32_t* data = nullptr;
};
struct World {
    bool ready = true, playing = true, dead = false, faded = false, focusEnabled = true;
    uint64_t pedA = 7;
    bool boost[3] = {false, false, false};
    int applies[3] = {0, 0, 0}, loudApplies[3] = {0, 0, 0}, rechargeSets = 0;
    bool engineOk = true, rechargeWired = true;
    // fake game objects
    alignas(16) uint8_t ped[0x100] = {};
    alignas(16) uint8_t stamina[0x40] = {};
    alignas(16) uint8_t ability[0x80] = {};
    alignas(16) uint8_t slot[0x10] = {};
    List focusList;
    alignas(16) uint8_t slots[2][0x10] = {};   // the ability slots Focus uses
    float meter[2][3] = {{17, 0, 17}, {17, 0, 17}};  // max, replacement max, level
    bool active[2] = {false, false}, inCombat = false, setWorks = true;
    int attackers = 0, meterSets = 0;
    alignas(16) uint8_t healthComp[0x30] = {};
    alignas(16) uint8_t healthObj[0x100] = {};
    uint32_t staminaTypes[4] = {}, focusTypes[4] = {};
} w;

float& recharge() { return *reinterpret_cast<float*>(w.healthObj + 0x7C); }
List& staminaList() { return *reinterpret_cast<List*>(w.stamina + 0x18); }

void setBoost(int b, bool on) {
    w.boost[b] = on;
    if (b == 1) staminaList().count = on ? 1 : 0;
    if (b == 2) w.focusList.count = on ? 1 : 0;
}

void setup() {
    const uint32_t id = 0x60123;
    std::memcpy(w.ped + 0x9C, &id, 4);
    staminaList().data = w.staminaTypes;
    w.staminaTypes[0] = 0xB;
    w.focusList.data = w.focusTypes;
    w.focusTypes[0] = 0xC;
    uint64_t slotPtr = reinterpret_cast<uintptr_t>(w.slot), none = 0;
    for (int s = 0; s < 2; ++s) {
        const uint64_t at = reinterpret_cast<uintptr_t>(w.slots[s]);
        std::memcpy(w.ability + 0x70 + 8 * s, &at, 8);
    }
    (void)none, (void)slotPtr;
    uint64_t obj = reinterpret_cast<uintptr_t>(w.healthObj);
    std::memcpy(w.healthComp + 0x20, &obj, 8);
    recharge() = 1.f;
}

float fromCell(uint64_t c) {
    uint32_t u = uint32_t(c);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

bool call(uint64_t id, const uint64_t* a, size_t n, uint64_t* r, size_t rc) {
    auto put = [&](uint64_t v) { if (r && rc) r[0] = v; };
    const bool me = n >= 2 && a[0] == w.pedA && a[1] == 0;
    switch (id) {
        case 0x6471F11FF69D8A77ull: if (r) { r[0] = w.pedA; r[1] = 0; } break;
        case 0x26A8372BB81C7A4Full: put(0); break;
        case 0x93551A734004CA67ull: assert(n == 1); put(w.playing); break;
        case 0x7736AFC7CCE82124ull: assert(n == 3 && me); put(w.dead); break;
        case 0x20D007B80AB8D37Full: put(w.faded); break;
        case 0x6F9A64F38E2B40A7ull: put(0); break;
        case 0xAD6886E212DF34E0ull: put(0); break;
        case 0xA062B76B21937A68ull: assert(n == 3 && me && a[2] < 2); put(w.focusEnabled); break;
        case 0x82569A0F4E9DDC34ull: assert(n == 3 && me && a[2] < 2); put(w.active[a[2]]); break;
        case 0x74C5D2DAF356C98Eull: {
            assert(n == 4 && me && a[2] < 2);
            float* m = w.meter[a[2]];
            const float f = fromCell(a[3]);
            assert(f >= 0 && f <= 1);
            if (w.setWorks) m[2] = f * (m[1] > 0 ? m[1] : m[0]);
            ++w.meterSets;
            break;
        }
        case 0x9959D871B7A60E03ull: assert(n == 4 && me && !a[2] && !a[3]); put(w.inCombat); break;
        case 0x72FB8748ABF848D7ull: assert(n == 3 && me); put(a[2] == 1u << 29 ? uint64_t(w.attackers) : 0); break;
        case 0xCB46515410D66217ull: {
            assert(n == 3 && me && a[2] < 2);
            uint32_t u;
            std::memcpy(&u, &w.meter[a[2]][2], 4);
            put(u);
            break;
        }
        case 0xB47AFE1F79A7F3ABull: case 0x5C7300FDB87C96D6ull: case 0x21568C7116B0B85Bull: {
            assert(n == 4 && me && a[2] == 1);
            const int b = id == 0xB47AFE1F79A7F3ABull ? 0 : id == 0x5C7300FDB87C96D6ull ? 1 : 2;
            ++w.applies[b];
            if (!a[3]) ++w.loudApplies[b];
            setBoost(b, true);
            break;
        }
        case 0x57C5EAAF21E4E6F8ull: assert(n == 3 && me); if (w.rechargeWired) recharge() = fromCell(a[2]); ++w.rechargeSets; break;
        case 0x158C3F087DC97878ull: put(200); break;
        case 0x17CDB10CB8FF5BE9ull: put(200); break;
        case 0x76C5574A88A5E358ull: case 0x49EC11AA34BD501Dull: put(0x42C80000); break;
        default: std::printf("unexpected native %llx\n", (unsigned long long)id); assert(false);
    }
    return true;
}

struct Head { uintptr_t rva; uint8_t b[8]; };
const Head kHeads[] = {
    {0x526E340, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F}}, {0x2B80FF0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}},
    {0x50DBE50, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}}, {0x037BC80, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00}},
    {0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C}}, {0x5A0DE80, {0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x89, 0xC8}},
    {0x0388C40, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xF6, 0x81, 0xAC}},
    {0x02837D0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xF6, 0x81, 0xAC}}, {0x5049640, {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15}},
};

// The story VM's memory: a character map with both leads, their objects, physiques and event lists; plus a decoy map.
constexpr size_t kArenaBytes = 3u << 20;
alignas(16) uint8_t arenaMem[kArenaBytes];
int writes = 0;
bool arenaUp = false;
template <class T> T& mem(size_t off) { return *reinterpret_cast<T*>(arenaMem + off); }
uint64_t ptr(size_t off) { return reinterpret_cast<uintptr_t>(arenaMem + off); }
constexpr size_t kMap = (2u << 20) - 16, kOwner[2] = {0x1000, 0x2000}, kPhys[2] = {0x3000, 0x4000},
                 kListAt[2] = {0x5000, 0x6000}, kArr[2] = {0x7000, 0x8000}, kDecoy = 0x9000;  // the map straddles a chunk
int32_t& clockOf(int who) { return mem<int32_t>(kOwner[who] + 0x60); }
int32_t& mealOf(int who) { return mem<int32_t>(kArr[who] + 40 + 8); }
uint8_t& hungryOf(int who) { return mem<uint8_t>(kOwner[who] + 0x81); }
void buildArena(int32_t now, int32_t meal) {
    std::memset(arenaMem, 0, sizeof arenaMem);
    const uint32_t key[2] = {0x072B3FF4u, 0xD058819Fu}, scope[2] = {0x25350E5Cu, 0xB3634B85u};
    mem<uint64_t>(kMap) = kBase + 0xABC4750;
    mem<uint32_t>(kMap + 8) = 2, mem<uint32_t>(kMap + 12) = 4;
    mem<uint64_t>(kMap + 16) = 24;
    mem<uint64_t>(kDecoy) = kBase + 0xABC4750;  // same type word, nonsense after it
    mem<uint64_t>(kDecoy + 8) = ~0ull;
    for (int w2 = 0; w2 < 2; ++w2) {
        const size_t entry = kMap + 40 + 24 * (w2 * 2 + 1);
        mem<uint64_t>(entry + 8) = key[w2], mem<uint64_t>(entry + 16) = ptr(kOwner[w2]);
        mem<uint32_t>(kOwner[w2] + 12) = key[w2], mem<uint32_t>(kOwner[w2] + 16) = uint32_t(w2);
        mem<uint32_t>(kOwner[w2] + 20) = scope[w2], mem<uint64_t>(kOwner[w2] + 0x50) = ptr(kPhys[w2]);
        clockOf(w2) = now;
        mem<uint32_t>(kPhys[w2] + 8) = key[w2], mem<uint64_t>(kPhys[w2] + 0x70) = ptr(kListAt[w2]);
        mem<uint64_t>(kListAt[w2] + 8) = ptr(kArr[w2]), mem<uint32_t>(kListAt[w2] + 16) = 3;
        mem<uint32_t>(kArr[w2] + 8) = 4, mem<uint32_t>(kArr[w2] + 16) = 8;
        const int32_t ev[6] = {now - 50000, 8, meal, 9, now + 777, 2};  // sleep, meal, weight
        std::memcpy(arenaMem + kArr[w2] + 40, ev, sizeof ev);
    }
}
// What gamemodes does each update (func_1f9369): the flag follows the event.
void gameUpdate() {
    for (int w2 = 0; w2 < 2; ++w2)
        if (!(mem<uint32_t>(kOwner[w2] + 0x58) & 4)) hungryOf(w2) = clockOf(w2) - mealOf(w2) >= 100800;
}
bool writeMem(uintptr_t addr, const void* data, size_t len) {
    assert(len == 4 && (addr == uintptr_t(&mealOf(0)) || addr == uintptr_t(&mealOf(1))));  // the meal time, nothing else
    std::memcpy(reinterpret_cast<void*>(addr), data, len);
    ++writes;
    return true;
}

bool readMem(uintptr_t addr, void* out, size_t len) {
    if (addr == kBase + 0xABCE178 || addr == kBase + 0xABCE1B0) {
        if (!arenaUp) return false;
        const uint64_t v = addr == kBase + 0xABCE178 ? ptr(0) : kArenaBytes;
        std::memcpy(out, &v, 8);
        return true;
    }
    if (addr >= kBase && addr < kBase + 0x6000000) {
        for (const Head& h : kHeads)
            if (addr == kBase + h.rva && len == 8) {
                std::memcpy(out, h.b, 8);
                if (!w.engineOk) static_cast<uint8_t*>(out)[0] ^= 0xFF;
                return true;
            }
        return false;
    }
    std::memcpy(out, reinterpret_cast<const void*>(addr), len);  // our own fake objects
    return true;
}

int win64Calls = 0;
bool win64(uintptr_t func, const uint64_t* a, size_t n, uint64_t* rax) {
    ++win64Calls;
    const uintptr_t rva = func - kBase;
    uint64_t v = 0;
    switch (rva) {
        case 0x526E340: {
            assert(n == 1);
            const uint64_t* h = reinterpret_cast<const uint64_t*>(a[0]);
            v = h[0] == w.pedA ? reinterpret_cast<uintptr_t>(w.ped) : 0;
            break;
        }
        case 0x2B80FF0: assert(n == 2 && a[0] == reinterpret_cast<uintptr_t>(w.ped) && a[1] == 10); v = w.boost[0]; break;
        case 0x50DBE50: assert(n == 1 && a[0] == 0x60123); v = reinterpret_cast<uintptr_t>(w.stamina); break;
        case 0x037BC80: {
            assert(n == 3);
            const uint32_t* types = reinterpret_cast<const uint32_t*>(a[1]);
            for (uint64_t i = 0; i < a[0]; ++i) v |= types[i] == a[2];
            v |= 0xABCD00;  // garbage above al
            break;
        }
        case 0x1248370: assert(n == 1); v = reinterpret_cast<uintptr_t>(w.ability); break;
        case 0x0388C40: {
            assert(n == 1);
            const int s = a[0] == reinterpret_cast<uintptr_t>(w.slots[1]);
            assert(s || a[0] == reinterpret_cast<uintptr_t>(w.slots[0]));
            v = reinterpret_cast<uintptr_t>(w.meter[s]) - 0x38;
            break;
        }
        case 0x5A0DE80: assert(n == 3 && a[2] == 2); v = reinterpret_cast<uintptr_t>(w.slot); break;
        case 0x02837D0: assert(n == 1 && a[0] == reinterpret_cast<uintptr_t>(w.slot)); v = reinterpret_cast<uintptr_t>(&w.focusList); break;
        case 0x5049640: assert(n == 1 && a[0] == 0x60123); v = reinterpret_cast<uintptr_t>(w.healthComp); break;
        default: std::printf("unexpected title call +%zx\n", size_t(rva)); assert(false);
    }
    *rax = v;
    return true;
}

void log(const char* s) { std::printf("  log: %s\n", s); }

}  // namespace

int main() {
    setup();
    double t = 0;
    auto run = [&](wellfed::WellFed& g, double secs) {
        for (double end = t + secs; t < end; t += 1.0 / 30) g.tick(t, w.ready);
    };
    auto applied = [] { return w.applies[0] + w.applies[1] + w.applies[2]; };

    wellfed::WellFed g({call, readMem, writeMem, win64, kBase, log});

    // Menu / loading: nothing.
    w.ready = false;
    run(g, 2);
    assert(applied() == 0 && win64Calls == 0);

    // Save loaded: buffs once the player has been steady for kSettle, shown on the HUD (not silent).
    w.ready = true;
    run(g, 1);
    assert(applied() == 0);
    run(g, wellfed::WellFed::kSettle + 0.5);
    assert(g.engine());
    assert(w.loudApplies[0] == 1 && w.loudApplies[1] == 1 && w.loudApplies[2] == 1);
    assert(w.boost[0] && w.boost[1] && w.boost[2]);

    // Steady: no further applies.
    run(g, 10);
    assert(applied() == 3);

    // Damage takes the health buff away: back on, silently, within a maintenance period.
    setBoost(0, false);
    run(g, wellfed::WellFed::kMaintain + 0.6);
    assert(w.boost[0] && w.applies[0] == 2 && w.loudApplies[0] == 1);
    assert(w.applies[1] == 1 && w.applies[2] == 1);

    // One that won't stick is retried no more often than kRetry.
    const int before = w.applies[1];
    for (double end = t + 10; t < end; t += 1.0 / 30) {
        setBoost(1, false);
        g.tick(t, true);
    }
    assert(w.applies[1] - before <= int(10 / wellfed::WellFed::kRetry) + 1);
    setBoost(1, true);

    // Hunger: the game's 0.25 goes back to 1.0; someone else's rate stays.
    recharge() = 0.25f;
    run(g, 1.2);
    assert(recharge() == 1.f);
    recharge() = 0.5f;
    run(g, 3);
    assert(recharge() == 0.5f);
    recharge() = 1.f;

    // Wasted: again after the respawn, shown.
    w.dead = true;
    setBoost(0, false), setBoost(1, false), setBoost(2, false);
    run(g, 3);
    assert(!w.boost[0]);  // not while dead
    w.dead = false;
    run(g, wellfed::WellFed::kSettle + 0.6);
    assert(w.loudApplies[0] == 2 && w.loudApplies[1] == 2 && w.loudApplies[2] == 2);

    // Character switch (new ped): again.
    w.pedA = 9;
    w.ped[0] = 1;
    run(g, wellfed::WellFed::kSettle + 0.6);
    assert(w.loudApplies[0] == 3);

    // Focus locked for this character: no Focus buff, no retries.
    w.pedA = 11;
    w.focusEnabled = false;
    setBoost(2, false);
    const int focusBefore = w.applies[2];
    run(g, wellfed::WellFed::kSettle + 10);
    assert(w.applies[2] == focusBefore && !w.boost[2]);
    w.focusEnabled = true;

    // Buffs off: lost ones stay lost. No hunger off: 0.25 stays.
    g.setBuffs(false);
    g.setNoHunger(false);
    setBoost(0, false);
    recharge() = 0.25f;
    const int all = applied();
    run(g, 10);
    assert(applied() == all && recharge() == 0.25f);
    // Back on: applied at once (shown), hunger lifted.
    g.setBuffs(true);
    g.setNoHunger(true);
    run(g, 1.5);
    assert(w.boost[0] && recharge() == 1.f);

    // Another build: buffs on load still work, no title calls, no hunger fix.
    {
        World saved = w;
        w = World{};
        setup();
        w.engineOk = false;
        win64Calls = 0;
        wellfed::WellFed g2({call, readMem, writeMem, win64, kBase, log});
        recharge() = 0.25f;
        run(g2, wellfed::WellFed::kSettle + 2);
        assert(!g2.engine() && win64Calls == 0);
        assert(w.loudApplies[0] == 1 && w.loudApplies[1] == 1 && w.loudApplies[2] == 1);
        assert(recharge() == 0.25f);
        w = saved;
    }

    // A read-out that doesn't follow the native (wrong field): checked once, then no hunger writes at all.
    {
        World saved = w;
        w = World{};
        setup();
        w.rechargeWired = false;
        wellfed::WellFed g3({call, readMem, writeMem, win64, kBase, log});
        recharge() = 0.25f;
        run(g3, wellfed::WellFed::kSettle + 5);
        assert(w.rechargeSets == 2 && recharge() == 0.25f);
        w = saved;
    }

    // Hunger itself: both leads hungry in the loaded save -> fed within seconds, and never hungry over days of game time.
    {
        World saved = w;
        w = World{};
        setup();
        arenaUp = true;
        const int32_t now = 900000;
        buildArena(now, now - 200000);
        gameUpdate();
        assert(hungryOf(0) && hungryOf(1));
        uint8_t before4[sizeof(uint32_t) * 6];
        std::memcpy(before4, arenaMem + kArr[0] + 40, sizeof before4);
        wellfed::WellFed g4({call, readMem, writeMem, win64, kBase, log});
        run(g4, wellfed::WellFed::kSettle + 4);
        assert(mealOf(0) == now && mealOf(1) == now && writes == 2);
        assert(!std::memcmp(before4, arenaMem + kArr[0] + 40, 8) &&  // sleep and weight events untouched
               !std::memcmp(before4 + 16, arenaMem + kArr[0] + 56, 8));
        gameUpdate();
        run(g4, 2);
        assert(!hungryOf(0) && !hungryOf(1) && writes == 2);  // recent meal: nothing written
        for (int step = 0; step < 5 * 24 * 6; ++step) {  // five game days, ten minutes a step
            clockOf(0) += 600, clockOf(1) += 600;
            gameUpdate();
            assert(!hungryOf(0) && !hungryOf(1));
            run(g4, 1.1);
        }
        // Sleeping 12 hours at once.
        clockOf(0) += 12 * 3600;
        gameUpdate();
        assert(!hungryOf(0));
        // Suspended by a mission: left alone, then fed when it resumes.
        mem<uint32_t>(kOwner[0] + 0x58) = 4;
        clockOf(0) += 40 * 3600;
        int32_t held = mealOf(0);
        run(g4, 3);
        assert(mealOf(0) == held);
        mem<uint32_t>(kOwner[0] + 0x58) = 0;
        run(g4, 2);
        assert(mealOf(0) == clockOf(0));
        // Switched off: left alone. On again: found again and fed.
        g4.setNoHunger(false);
        clockOf(0) += 30 * 3600;
        held = mealOf(0);
        run(g4, 5);
        assert(mealOf(0) == held);
        g4.setNoHunger(true);
        run(g4, 4);
        assert(mealOf(0) == clockOf(0));
        // The object is replaced (reload in place): the stale one is not written to any more.
        mem<uint32_t>(kOwner[0] + 12) = 0x1234;
        clockOf(0) += 30 * 3600;
        held = mealOf(0);
        run(g4, 5);
        assert(mealOf(0) == held);
        // Two different objects claiming to be Jason: neither is touched.
        buildArena(now, now - 200000);
        std::memcpy(arenaMem + 0xA000, arenaMem + kOwner[0], 0x100);
        std::memcpy(arenaMem + 0xB000, arenaMem + kMap, 40 + 24 * 4);
        mem<uint64_t>(0xB000 + 40 + 24 + 16) = ptr(0xA000);
        wellfed::WellFed g5({call, readMem, writeMem, win64, kBase, log});
        run(g5, wellfed::WellFed::kSettle + 5);
        assert(mealOf(0) == now - 200000 && mealOf(1) == now);
        // Lucia's object turns up later: found by itself, while Jason stays fed.
        buildArena(now, now - 200000);
        mem<uint32_t>(kOwner[1] + 12) = 0;
        wellfed::WellFed g6({call, readMem, writeMem, win64, kBase, log});
        run(g6, wellfed::WellFed::kSettle + 5);
        assert(mealOf(0) == now && mealOf(1) == now - 200000);
        mem<uint32_t>(kOwner[1] + 12) = 0xD058819Fu;
        run(g6, 70);
        assert(mealOf(1) == now);
        arenaUp = false;
        w = saved;
    }

    // Focus: kept outside combat, drained in it.
    for (int slot = 0; slot < 2; ++slot) {
        World saved = w;
        w = World{};
        setup();
        wellfed::WellFed f({call, readMem, writeMem, win64, kBase, log});
        run(f, wellfed::WellFed::kSettle + 1);
        float* m = w.meter[slot];
        auto use = [&](double secs, float perSec = 1.f) {  // Focus on, draining
            w.active[slot] = true;
            for (double end = t + secs; t < end; t += 1.0 / 30) {
                m[2] = m[2] - perSec / 30 > 0 ? m[2] - perSec / 30 : 0;
                f.tick(t, true);
            }
            w.active[slot] = false;
        };
        assert(w.meterSets == 0);
        use(60);  // far longer than a full meter
        assert(std::fabs(m[2] - 17) < 1e-3f && w.meterSets > 1000);
        // In a fight, either side's doing: drains, and is not given back afterwards.
        w.inCombat = true;
        use(3);
        assert(std::fabs(m[2] - 14) < 0.12f);
        w.inCombat = false, w.attackers = 2;
        use(3);
        assert(std::fabs(m[2] - 11) < 0.12f);
        w.attackers = 0;
        use(2);  // a lull: still the fight
        assert(std::fabs(m[2] - 9) < 0.12f);
        run(f, 2);
        const float left = m[2];
        use(20);  // over: held where it was left, not refilled
        assert(std::fabs(m[2] - left) < 1e-3f);
        // Earned Focus counts; what starting Focus costs comes back.
        m[2] = 12;
        run(f, 0.1);
        w.active[slot] = true, m[2] = 9;
        f.tick(t += 1.0 / 30, true);
        assert(std::fabs(m[2] - 12) < 1e-3f);
        w.active[slot] = false;
        run(f, 0.1);
        // A mission setting the meter is left alone, also while Focus is on.
        m[2] = 4.25f;
        run(f, 1);
        assert(m[2] == 4.25f);
        w.active[slot] = true;
        run(f, 0.1);
        m[2] = 0;
        run(f, 1);
        assert(m[2] == 0);
        w.active[slot] = false;
        // Buffed maximum, then the buff ends: held at the lower maximum.
        m[1] = 20, m[2] = 20;
        run(f, 0.1);
        use(5);
        assert(std::fabs(m[2] - 20) < 1e-3f);
        m[1] = 19, m[2] = 19;
        run(f, 1);
        use(5);
        assert(std::fabs(m[2] - 19) < 1e-3f);
        // Wasted, a new ped and Focus locked: the old level is not carried over.
        w.dead = true;
        run(f, 1);
        m[2] = 5;
        w.dead = false;
        run(f, wellfed::WellFed::kSettle + 1);
        assert(m[2] == 5);
        w.pedA = 21, m[2] = 4.5f;
        run(f, wellfed::WellFed::kSettle + 1);
        assert(m[2] == 4.5f);
        // Switched off: drains.
        f.setKeepFocus(false);
        use(2);
        assert(m[2] < 2.6f);
        f.setKeepFocus(true);
        run(f, 0.1);
        const float on = m[2];
        use(2);
        assert(std::fabs(m[2] - on) < 1e-3f);
        // A setter that does nothing: no fight with the game, the meter just drains.
        w.setWorks = false;
        use(1);
        assert(m[2] < on - 0.9f);
        w = saved;
    }
    // Another build: never touched.
    {
        World saved = w;
        w = World{};
        setup();
        w.engineOk = false;
        wellfed::WellFed f({call, readMem, writeMem, win64, kBase, log});
        run(f, wellfed::WellFed::kSettle + 1);
        w.active[0] = true, w.meter[0][2] = 16;
        run(f, 1);
        assert(w.meterSets == 0 && w.meter[0][2] == 16);
        w = saved;
    }

    std::printf("core_test: all checks passed\n");
    return 0;
}
