// Offline check of Leonida Senses against a fake title image: real addresses and layouts, mocked natives and functions.
#include <sys/mman.h>

#undef NDEBUG
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "senses_core.h"

using namespace senses;

namespace {

uint8_t* img;  // title base
template <class T> T& at(uint8_t* p, size_t off) { return *reinterpret_cast<T*>(p + off); }
uint64_t addr(const void* p) { return reinterpret_cast<uintptr_t>(p); }

struct Pool { uint64_t data; uint32_t stride, count; uint8_t rest[24]; uint64_t flags; uint32_t mask; };
constexpr int kCap = 128, kStride = 0x110;
alignas(16) uint8_t objects[kCap][kStride], peds[4][kStride], cars[4][kStride];
uint32_t objectFlags[kCap], pedFlags[4], carFlags[4];
Pool pools[5];
uint8_t targets[150][11];
uint32_t targetFlags[150];
Pool targetPool;
alignas(16) uint8_t comp[0x80], ability[2][0x400];

alignas(16) uint8_t effect[0x130], layers[7 * 0x38], curves[5 * 0x80];  // Focus's screen effect
uint64_t holder;
alignas(16) uint8_t sounds[2][0x70];  // Focus's

struct World {
    int mixStops = 0, mixStarts = 0;
    bool aiming = false;
    bool playing = true, driving = false, cutscene = false, combat = false, fail = false;
    int attackers = 0;
    uint64_t ped = 7;
    std::map<uint64_t, int> loot;          // object -> class
    std::set<uint32_t> weapons;            // entity ids
    int grounds = 0;
    float ground = 1.95f;
    std::map<uint32_t, uint64_t> parents;  // entity id -> parent
    std::set<uint64_t> dead;
    std::map<uint64_t, uint32_t> quality;  // animal -> record; 0x11 can be sold, 0x12 can't
    std::map<uint64_t, uint64_t> skeleton;
    std::set<int> blips;
    std::set<uint64_t> glow;
    int nextBlip = 1, submits = 0, on = 0, off = 0;
    bool readOnlyTitle = true;
    int writes = 0;
    uint64_t keepFocus = 0;
    bool sprinting = false;
} w;
double now = 0;

uint32_t makeId(int type, int slot, uint32_t gen) { return uint32_t(slot) | uint32_t(type) << 17 | gen << 22; }
void place(uint8_t* e, int type, uint32_t id, float x, float y, float z) {
    const int sx = int(std::floor(x / 32)), sy = int(std::floor(y / 32));
    e[0x30] = uint8_t(type);
    at<uint32_t>(e, 0x9C) = id;
    at<float>(e, 0x70) = x - 32.f * float(sx);
    at<float>(e, 0x74) = y - 32.f * float(sy);
    at<float>(e, 0x78) = z;
    at<int16_t>(e, 0x7C) = int16_t(sx);
    at<int16_t>(e, 0x7E) = int16_t(sy);
}
constexpr float X = -572, Y = 1150, Z = 2;  // negative and multi-sector, as in the game
uint8_t* object(int slot, float dx, int loot, uint32_t gen = 5) {
    place(objects[slot], 4, makeId(4, slot, gen), X + dx, Y, Z);
    objectFlags[slot] = gen << 17 | 1;
    w.loot[addr(objects[slot])] = loot;
    return objects[slot];
}
void focusTarget(int slot, uint32_t id) {
    std::memcpy(targets[slot], &id, 4);
    targetFlags[slot] = 1;
}

bool call(uint64_t id, const uint64_t* a, size_t n, uint64_t* r, size_t) {
    uint64_t v = 0;
    switch (id) {
        case 0xD3F03E97A81BA832ull: assert(n == 2 && a[0] == w.ped); v = w.sprinting; break;
        case 0x6471F11FF69D8A77ull: v = w.ped; break;
        case 0x26A8372BB81C7A4Full: break;
        case 0x93551A734004CA67ull: assert(n == 1); v = w.playing; break;
        case 0x7736AFC7CCE82124ull: assert(n == 3 && a[0] == w.ped); break;
        case 0x20D007B80AB8D37Full: case 0x6F9A64F38E2B40A7ull: case 0xAD6886E212DF34E0ull: break;
        case 0xB41E31626C906982ull: assert(n == 1); v = w.aiming; break;
        case 0x5729033625EDA6F2ull: v = w.cutscene; break;
        case 0xE2DA35F466854298ull: assert(n == 5 && a[0] == w.ped); v = w.driving; break;
        case 0x9959D871B7A60E03ull: assert(n == 4); v = w.combat; break;
        case 0x72FB8748ABF848D7ull: assert(n == 3); v = a[2] ? uint64_t(w.attackers) : 0; break;
        case 0xD4EA5753445EBFF9ull: assert(n == 3 && a[2] == 1); at<uint8_t>(ability[1], 0xA9) |= 2; ++w.on; break;
        case 0x10FE878A519C8447ull: assert(n == 4 && a[2] == 1); at<uint8_t>(ability[1], 0xA9) &= uint8_t(~2); ++w.off; break;
        case 0x09692FFDAAB262ACull: assert(n == 3 && a[0] == 0x7D199FA6u); v = uint64_t(w.nextBlip); w.blips.insert(w.nextBlip++); break;
        case 0x40E921D099D2C9B5ull: case 0x84D05DA82C78BBE9ull: assert(n == 2 && w.blips.count(int(a[0])) && a[1]); break;
        case 0x9CE61954D5D63565ull: {
            assert(n == 4 && a[2] % 16 == 0 && a[3] % 16 == 0);
            ++w.grounds;
            reinterpret_cast<float*>(a[2])[0] = w.ground;
            reinterpret_cast<float*>(a[3])[2] = 1;
            v = 1;
            break;
        }
        case 0xB8555AB50D3C3625ull: assert(n == 1 && w.blips.erase(*reinterpret_cast<int*>(a[0])) == 1); break;
        default: std::printf("unexpected native %llx\n", (unsigned long long)id); assert(false);
    }
    if (r) r[0] = v, r[1] = 0;
    return true;
}
bool readMem(uintptr_t p, void* out, size_t n) { assert(p > 0x10000); std::memcpy(out, reinterpret_cast<void*>(p), n); return true; }
bool writeMem(uintptr_t p, const void* in, size_t n) {
    bool mine = false;  // only the two Focus values and the grey's curves may ever be written
    for (int c = 0; c < 5; ++c) mine = mine || p == addr(curves) + size_t(c) * 0x80 + 0x24;
    for (auto& a : ability) mine = mine || p == addr(a) + 0x78 || p == addr(a) + 0xC4;
    for (auto& s : sounds) if (p == addr(s) + 0x10) { assert(n == 8); std::memcpy(reinterpret_cast<void*>(p), in, n); return true; }
    assert(mine && n == 4);
    ++w.writes;
    std::memcpy(reinterpret_cast<void*>(p), in, n);
    return true;
}
bool win64(uintptr_t f, const uint64_t* a, size_t n, uint64_t* rax) {
    if (w.fail) return false;
    *rax = 0;
    switch (f - addr(img)) {
        case 0x14EA9B0: assert(n == 2 && a[0] == 0x777 && a[1] == 0); ++w.mixStops; break;
        case 0x5DC890: assert(n == 4 && a[0] == 0xC2460F07 && a[2] % 16 == 0 && a[3] == 1); ++w.mixStarts; *reinterpret_cast<uint64_t*>(a[1]) = 0x777; break;
        case 0x28DFD70: assert(n == 1 && a[0] == 0x0CCBB65B); *rax = addr(&holder); break;
        case 0xD0F070: assert(n == 3 && a[0] && a[1] <= 1 && a[2] == 5); if (a[1]) w.glow.insert(a[0]); else w.glow.erase(a[0]); ++w.submits; break;
        case 0x35D52D0: assert(n == 1 && a[0] % 16 == 0); std::memcpy(img + 0x6B531E0, reinterpret_cast<void*>(a[0]), 16); break;
        case 0x51D0BC0: *rax = 0xAB00u | uint64_t(w.loot.at(a[0])); break;  // only the low byte counts
        case 0x4FA4A90: assert(n == 1); *rax = w.weapons.count(uint32_t(a[0])) ? 0x555 : 0; break;
        case 0x526E340: *rax = *reinterpret_cast<uint64_t*>(a[0]) == w.ped ? addr(peds[0]) : 0; break;
        case 0x1248370: assert(a[0] == addr(peds[0])); *rax = addr(comp); break;
        case 0x4DE6230: { auto i = w.parents.find(uint32_t(a[0])); if (i != w.parents.end()) *rax = i->second; break; }
        case 0x437550: assert(n == 1); *rax = 0xAB00u | uint64_t(w.dead.count(a[0])); break;
        case 0x2145500: { assert(n == 1 && w.dead.count(a[0])); auto i = w.quality.find(a[0]); if (i != w.quality.end()) *rax = i->second; break; }
        case 0x4514930: assert(n == 2 && a[0] == 0xFD7CB6DFu && a[1]); *rax = 0xAB00u | uint64_t(a[1] == 0x11); break;
        case 0x4E258A0: { assert(n == 1); auto i = w.skeleton.find(a[0]); if (i != w.skeleton.end()) *rax = i->second; break; }
        default: assert(!"unexpected title call");
    }
    return true;
}
int query(uintptr_t f, const float c[4], float radius, void** out, int cap) {
    assert(f == addr(img) + 0x2672220 && std::fabs(c[0] - X) < .01f && std::fabs(c[1] - Y) < .01f);
    if (w.fail) return -1;
    int n = 0;
    for (int i = 0; i < kCap && n < cap; ++i)
        if (objectFlags[i]) out[n++] = objects[i];
    (void)radius;
    return n;
}

void head(uintptr_t rva, std::initializer_list<int> b) { size_t i = 0; for (int v : b) img[rva + i++] = uint8_t(v); }
void setup() {
    img = static_cast<uint8_t*>(mmap(nullptr, 0xB06D000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    assert(img != MAP_FAILED);
    head(0x35D52D0, {0xC5, 0xF8, 0x28, 0x01, 0xC5, 0xF8, 0x29, 0x05, 0x04, 0xDF, 0x57, 0x03});
    head(0x28DFD70, {0x85, 0xC9, 0x74, 0x76, 0x44, 0x8B, 0x05, 0xAD, 0x63, 0x29, 0x08, 0x45});
    holder = addr(effect);
    head(0x5DC890, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x89, 0xCE, 0xB9});
    head(0x14EA9B0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE});
    for (size_t i = 0; i < 2; ++i) {
        at<uint64_t>(img, 0xAAC19E0 + 8 * i) = addr(sounds[i]);
        at<uint64_t>(sounds[i], 0) = addr(img) + (i ? 0x61DDEB0 : 0x61DDE60);
        at<uint32_t>(sounds[i], 0x60) = i ? 0x3945D722 : 0xC2460F07;
    }
    at<uint32_t>(effect, 0) = 0x0CCBB65B, at<uint32_t>(effect, 0x28) = 7, at<uint64_t>(effect, 0x30) = addr(layers);
    at<uint32_t>(effect, 0x118) = 5, at<uint64_t>(effect, 0x120) = addr(curves);
    at<uint32_t>(layers, 2 * 0x38 + 8) = 1, at<uint32_t>(layers, 3 * 0x38 + 8) = 2;
    const uint32_t drives[5] = {0, 2, 2, 3, 6};
    for (size_t c = 0; c < 5; ++c) at<uint32_t>(curves, c * 0x80 + 0x68) = drives[c], at<float>(curves, c * 0x80 + 0x24) = 1;
    head(0xD0F070, {0x84, 0xD2, 0x75, 0x0F, 0xC5, 0xF0, 0x57, 0xC9, 0x41, 0xB8, 0xFF, 0xFF});
    head(0x51D0BC0, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x85, 0xC9});
    head(0x4FA4A90, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x08, 0x00});
    head(0x2672220, {0x56, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x94, 0x24});
    head(0x526E340, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85});
    head(0x1248370, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE9});
    head(0x4DE6230, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0});
    head(0xC4AB10, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20});
    head(0x437550, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x40, 0xB6, 0x01, 0x48, 0x85});
    head(0x2145500, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x31, 0xF6, 0x48, 0x85, 0xC9, 0x74, 0x22});
    head(0x4514930, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xCE, 0x89, 0xD1, 0xE8, 0xF2, 0xEA});
    head(0x4E258A0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0xE8, 0x43, 0x00, 0x00});
    pools[4] = {addr(objects), kStride, kCap, {}, addr(objectFlags), 1};
    pools[3] = {addr(peds), kStride, 4, {}, addr(pedFlags), 1};
    pools[2] = {addr(cars), kStride, 4, {}, addr(carFlags), 1};
    for (int t = 2; t < 5; ++t) at<uint64_t>(img, 0xABBE7C0 + 8 * size_t(t)) = addr(&pools[t]);
    targetPool = {addr(targets), 11, 150, {}, addr(targetFlags), 1};
    at<uint64_t>(img, 0x9E24F60) = addr(&targetPool);
    place(peds[0], 3, makeId(3, 0, 1), X, Y, Z);
    place(peds[1], 3, makeId(3, 1, 1), X + 2, Y, Z);
    pedFlags[0] = pedFlags[1] = 1u << 17 | 1;
    place(cars[0], 2, makeId(2, 0, 1), X + 3, Y, Z);
    carFlags[0] = 1u << 17 | 1;
    for (int s = 0; s < 2; ++s) {
        at<uint64_t>(comp, 0x70 + 8 * size_t(s)) = addr(ability[s]);
        at<uint64_t>(ability[s], 0) = addr(img) + (s ? 0x62F94E0 : 0x62F8CA0);
    }
    at<float>(ability[1], 0xC4) = 30;
}
float speed(int s) { return at<float>(ability[s], 0x78); }
float& countdown() { return at<float>(ability[1], 0xC4); }
void focusActive(int s, bool on) { uint8_t& f = at<uint8_t>(ability[s], 0xA9); f = uint8_t(on ? f | 2 : f & ~2); }
bool isActive() { return at<uint8_t>(ability[1], 0xA9) & 2; }

void say(const char* t) { std::printf("  %s\n", t); }
void run(Senses& m, double seconds, bool chord = false, bool key = false, bool ready = true) {
    for (double end = now + seconds; now < end; now += 1.0 / 30) m.tick(now, ready, chord, key);
}
void reset() {
    for (size_t c = 0; c < 5; ++c) at<float>(curves, c * 0x80 + 0x24) = 1;
    std::memset(objectFlags, 0, sizeof objectFlags);
    std::memset(targetFlags, 0, sizeof targetFlags);
    w = World{};
    focusActive(0, false), focusActive(1, false);
    at<float>(ability[0], 0x78) = at<float>(ability[1], 0x78) = 0;
    countdown() = 30;
    at<float>(img, 0x6B531E0) = at<float>(img, 0x6B531E4) = 0, at<float>(img, 0x6B531E8) = 1;
}
const Host host{call, readMem, writeMem, win64, query, 0, say, &w.keepFocus};
float* colour() { return &at<float>(img, 0x6B531E0); }
Host real() { Host h = host; h.titleBase = addr(img); return h; }
void plain(Senses& m) { m.set.style = kSweep, m.set.sweepByKind = m.set.slowMusic = false, m.set.dots = true, m.set.range = 20; }

}  // namespace

int main() {
    setup();
    {   // loot in its colours, fainter far away; held, carried, far and plain things left alone
        reset();
        Senses m(real()); plain(m);
        uint8_t* cash = object(1, 2, 1); uint8_t* drugs = object(2, 4, 2); uint8_t* gun = object(3, 5, 3);
        object(4, 6, 8); object(5, 19, 1); object(6, 25, 1); object(7, 1, 0);
        w.parents[at<uint32_t>(object(8, 2, 3), 0x9C)] = addr(peds[1]);   // in someone's hand
        w.parents[at<uint32_t>(object(9, 3, 1), 0x9C)] = addr(cars[0]);   // in a car
        w.parents[at<uint32_t>(object(10, 3, 1), 0x9C)] = addr(objects[7]);  // on a table
        m.set.markers = true;
        run(m, 1);
        assert(w.glow.size() == 6 && std::fabs(colour()[0] - .6f) < .01f && colour()[2] < .2f);
        assert(w.blips.size() == 6);
        static Mark mk[64];
        assert(m.marks(mk, 64) == 6 && mk[0].dot && std::fabs(mk[0].at[1] - Y) < .01f);
        const int steady = w.submits;  // nothing changes: nothing is sent again
        run(m, 2);
        assert(w.submits == steady);
        m.set.brightness = 100; run(m, 1); assert(colour()[0] == 1);
        objectFlags[1] = 6u << 17 | 1;  // taken; its slot is reused by something else
        at<uint32_t>(objects[1], 0x9C) = makeId(4, 1, 6);
        w.loot[addr(cash)] = 0;
        w.glow.erase(addr(cash));  // gone with the object
        run(m, 1);
        assert(w.blips.size() == 5 && m.marks(mk, 64) == 5);
        m.set.show[kDrugs] = false;
        run(m, 1);
        assert(!w.glow.count(addr(drugs)) && w.blips.size() == 4);
        m.set.dots = m.set.markers = false;
        run(m, 1);
        assert(w.blips.empty() && m.marks(mk, 64) == 0 && w.glow.count(addr(gun)));
        m.set.outlines = false;
        run(m, 1);
        assert(w.glow.empty() && colour()[0] == 0 && colour()[2] == 1);  // the title's colour is back
    }
    {   // doors and usable things from Focus's list; loot on it keeps its colour; stale ids and people skipped
        reset();
        Senses m(real()); plain(m);
        uint8_t* door = object(1, 3, 0); uint8_t* cash = object(2, 3, 1); uint8_t* away = object(3, 15, 0);
        focusTarget(0, at<uint32_t>(door, 0x9C)); focusTarget(1, at<uint32_t>(cash, 0x9C)); focusTarget(2, at<uint32_t>(away, 0x9C));
        focusTarget(3, makeId(4, 1, 4)); focusTarget(4, makeId(3, 1, 1)); focusTarget(5, 0xFFFFFFFF); focusTarget(6, makeId(4, 120, 1));
        run(m, 1);
        assert(w.glow.size() == 2 && w.glow.count(addr(door)) && w.glow.count(addr(cash)) && w.blips.size() == 1);
        // fight, car, cutscene, Focus: all gone, and back afterwards
        for (int k = 0; k < 5; ++k) {
            m.set.noTint = false;
            w.combat = k == 0; w.attackers = k == 1; w.driving = k == 2; w.cutscene = k == 3; focusActive(1, k == 4);
            run(m, 1);
            static Mark mk[4];
            assert(w.glow.empty() && w.blips.empty() && colour()[2] == 1 && m.marks(mk, 4) == 0);
            w.combat = w.driving = w.cutscene = false; w.attackers = 0; focusActive(1, false);
            run(m, 4);
            assert(w.glow.size() == 2 && colour()[2] < 1);
        }
        const int before = w.submits;  // loading: the old entities are never touched again
        run(m, .5, false, false, false);
        assert(w.submits == before && colour()[2] == 1);
    }
    {   // a gun the player dropped: only on Focus's list, with a class of its own; still a weapon, in its colour and range
        reset();
        Senses m(real()); plain(m);
        uint8_t* gun = object(1, 15, 9);
        focusTarget(0, at<uint32_t>(gun, 0x9C));
        run(m, 1); assert(w.glow.empty());  // 15 m is too far for a usable thing
        w.weapons.insert(at<uint32_t>(gun, 0x9C));
        run(m, 1); assert(w.glow.count(addr(gun)) && w.blips.size() == 1);
        m.set.show[kUsable] = false; run(m, 1); assert(w.glow.size() == 1);
        m.set.show[kWeapons] = false; m.set.show[kUsable] = true; run(m, 1); assert(w.glow.empty());
    }
    {   // the shape of an animal with far more joints than it can have parts: legs thinner than the back
        static float joints[200][3];
        for (int i = 0; i < 80; ++i) joints[i][0] = float(i) * .0125f, joints[i][1] = 0, joints[i][2] = 0;           // the back, 1 m
        for (int i = 0; i < 120; ++i) joints[80 + i][0] = i < 60 ? .25f : .75f, joints[80 + i][1] = 0, joints[80 + i][2] = -.01f * float(i % 60);  // two legs
        senses::Body b;
        senses::Body::shape(joints, 200, .3f, 1, b);
        assert(b.parts > 20 && b.parts <= senses::Body::kMostParts);
        for (int i = 0; i < b.parts * 2; ++i) {
            const float* e = b.ends[i];
            if (e[2] < -.45f) assert(e[3] < .07f);
            if (e[2] == 0 && std::fabs(e[0] - .5f) < .05f) assert(e[3] > .09f);
        }
        senses::Body::shape(joints, 1, .3f, 1, b); assert(!b.parts);
        for (auto& j : joints) j[0] = j[1] = j[2] = 0;
        senses::Body::shape(joints, 200, .3f, 1, b); assert(!b.parts);  // all in one place
    }
    {   // carcasses: only dead animals that can be sold, not carried or in a vehicle, in a box around the bones as they lie
        reset();
        Senses m(real()); plain(m);
        m.scene = true, m.set.markers = false, m.set.style = kOutline;
        uint8_t* deer = peds[2]; uint8_t* other = peds[3];
        const uint32_t id = makeId(3, 2, 1);
        place(deer, 3, id, X + 4, Y, Z), place(other, 3, makeId(3, 3, 1), X + 5, Y, Z);
        pedFlags[2] = pedFlags[3] = 1u << 17 | 1;
        alignas(16) static uint8_t model[0x100], skeleton[0x200];
        const float lo[3] = {-.05f, -.9f, -.6f}, hi[3] = {.05f, 1.f, .4f};
        std::memcpy(model + 0x30, lo, sizeof lo), std::memcpy(model + 0x40, hi, sizeof hi);
        for (int k = 0; k < 3; ++k) at<float>(deer, 0x40 + 20 * size_t(k)) = at<float>(other, 0x40 + 20 * size_t(k)) = 1;
        at<uint64_t>(deer, 0x20) = at<uint64_t>(other, 0x20) = addr(model);
        // a line of bones at 30 degrees along the ground below its middle; two helper bones far above
        constexpr int kBones = 13;
        static float data[12 + 2 * kBones * 12];
        for (float& f : data) f = 99;  // the stored ones must not be used
        for (int i = 0; i < kBones; ++i) {
            const float along = float(i) * .15f - .75f, c = std::cos(.5235988f), s = std::sin(.5235988f);
            float* p = data + 12 + (kBones + i) * 12 + 4;
            p[0] = along * c, p[1] = along * s, p[2] = -.5f;
            if (i >= kBones - 2) p[0] = 0, p[1] = 0, p[2] = 1.8f + .1f * float(i - kBones);
        }
        at<uint64_t>(skeleton, 0) = addr(data), at<int32_t>(skeleton, 0x1D8) = kBones;
        w.skeleton[addr(deer)] = addr(skeleton);
        w.quality[addr(deer)] = 0x11, w.quality[addr(other)] = 0x12;
        static Mark s[4];
        run(m, 1); assert(m.marks(s, 4) == 0);  // alive
        w.dead = {addr(deer), addr(other), addr(peds[1])};  // and an animal nobody buys, and a person
        run(m, 1);
        assert(m.marks(s, 4) == 1 && s[0].kind == kCarcasses && w.glow.empty());
        const float half = std::sin(.5235988f), whole = std::cos(.5235988f), tip = .05f;
        assert(std::fabs(s[0].axes[0][0] - whole) < .01f && std::fabs(s[0].axes[0][1] - half) < .01f && s[0].axes[2][2] == 1);
        assert(std::fabs(s[0].axes[1][0] + half) < .01f && std::fabs(s[0].axes[1][1] - whole) < .01f);
        assert(std::fabs(s[0].lo[0] + .75f + tip) < .01f && std::fabs(s[0].hi[0] - .75f - tip) < .01f);
        // its shape: a rod along the bones, no thicker than its model, inside its box
        static senses::Body bodies[2];
        assert(m.bodies(bodies, 2) == 1 && s[0].body == 0 && bodies[0].parts == kBones - 3);
        float thin = 9, thick = 0;
        for (int i = 0; i < bodies[0].parts * 2; ++i) {
            const float* e = bodies[0].ends[i];
            assert(std::fabs(e[1]) < .001f && std::fabs(e[2] + .5f) < .001f);
            for (int k = 0; k < 3; ++k) assert(e[k] - e[3] > s[0].lo[k] - .001f && e[k] + e[3] < s[0].hi[k] + .001f);
            thin = std::fmin(thin, e[3]), thick = std::fmax(thick, e[3]);
        }
        assert(std::fabs(thin - tip) < .001f && std::fabs(thick - tip) < .001f);
        // a small one, just over half its model's size; and a size that can't be
        const senses::Mark full = s[0];
        at<float>(deer, 0x4C) = .2f, at<float>(deer, 0x5C) = -.45f, at<float>(deer, 0x6C) = -.4f;
        run(m, 1); assert(m.marks(s, 4) == 1);
        for (int k = 0; k < 3; ++k) {
            const float size = k == 2 ? .6f : .55f;
            static senses::Body small[2];
            assert(m.bodies(small, 2) == 1 && std::fabs(small[0].ends[3][k] - bodies[0].ends[3][k] * size) < .001f);
            assert(std::fabs(s[0].lo[k] - full.lo[k] * size) < .001f && std::fabs(s[0].hi[k] - full.hi[k] * size) < .001f);
        }
        at<float>(deer, 0x5C) = at<float>(deer, 0x6C) = -1; run(m, 1); assert(m.marks(s, 4) == 1 && s[0].lo[0] == full.lo[0]);
        at<float>(deer, 0x4C) = at<float>(deer, 0x5C) = at<float>(deer, 0x6C) = 0; run(m, 1);
        m.scene = false; run(m, 1); assert(w.glow.count(addr(deer)) && w.glow.size() == 1); m.scene = true;
        for (uint8_t* by : {cars[0], peds[0]}) {
            w.parents[id] = addr(by); run(m, 1); assert(m.marks(s, 4) == 0 && w.glow.empty());
            w.parents.clear(); run(m, 1); assert(m.marks(s, 4) == 1);
        }
        w.skeleton.clear(); run(m, 1); assert(m.marks(s, 4) == 1 && s[0].lo[1] == -.9f && s[0].axes[0][0] == 1 && s[0].body < 0);  // its model's box
        w.skeleton[addr(deer)] = addr(skeleton);
        at<int32_t>(skeleton, 0x1D8) = 5000; run(m, 1); assert(m.marks(s, 4) == 1 && s[0].lo[1] == -.9f);
        at<int32_t>(skeleton, 0x1D8) = kBones;
        m.set.show[kCarcasses] = false; run(m, 1); assert(m.marks(s, 4) == 0); m.set.show[kCarcasses] = true;
        m.set.dots = true; run(m, 1); assert(w.blips.size() == 1);
        pedFlags[2] = 0; run(m, 1); assert(m.marks(s, 4) == 0 && w.blips.empty());  // sold
        pedFlags[3] = 0;
    }
    {   // outlines: the object's own box and axes for the front end to draw; the sweep only where it can't
        reset();
        Senses m(real()); plain(m);
        m.scene = true;
        m.set.markers = false;
        m.set.style = kOutline;
        uint8_t* o = object(1, 2, 1);
        alignas(16) static uint8_t model[0x100];
        for (int k = 0; k < 3; ++k) at<float>(model, 0x30 + 4 * size_t(k)) = k ? -.25f : -1, at<float>(model, 0x40 + 4 * size_t(k)) = k ? .25f : 1;
        at<uint64_t>(o, 0x20) = addr(model);
        for (int k = 0; k < 3; ++k) at<float>(o, 0x40 + 20 * size_t(k)) = 1;
        run(m, 1);
        static Mark s[4];
        assert(m.marks(s, 4) == 1 && !s[0].dot && s[0].lo[0] == -1 && s[0].hi[2] == .25f && s[0].axes[1][1] == 1 && s[0].axes[1][0] == 0);
        assert(std::fabs(s[0].at[0] - X - 2) < .01f && s[0].kind == kCash && w.glow.empty() && colour()[2] == 1);
        assert(!s[0].grow[0] && !s[0].grow[1] && !s[0].grow[2]);  // only guns have parts
        // its box goes down to Z - .25; the ground is above that, asked for once until the thing moves
        assert(w.grounds == 1 && s[0].up[2] == 1);
        const auto floor = [&] { run(m, 1); assert(m.marks(s, 4) >= 1); return s[0].floor; };
        assert(std::fabs(floor() - (-.25f + .12f + .02f)) < .001f);  // ground at -.05: that much of a box isn't ground
        w.ground = Z - .2f; at<float>(o, 0x78) += .05f; assert(std::fabs(floor() - (-.25f + .02f)) < .001f && w.grounds == 2);
        w.ground = Z - 3; at<float>(o, 0x78) -= .05f; assert(std::fabs(floor() - (-.25f + .02f)) < .001f && w.grounds == 3);  // in the air, or on a table
        w.ground = Z - .2f; at<float>(o, 0x74) += .1f; assert(std::fabs(floor() - (-.2f + .02f)) < .001f);
        m.set.markers = true; run(m, 1); assert(m.marks(s, 4) == 2 && s[1].dot && std::fabs(s[1].at[2] - Z - .25f) < .01f);
        m.scene = false; run(m, 1); assert(w.glow.size() == 1);  // no upscaler: the sweep instead
        m.scene = true; run(m, 1); assert(w.glow.empty());
        m.set.style = kSweepOutline; run(m, 1); assert(m.marks(s, 4) == 2 && w.glow.size() == 1);
        m.set.style = kSweep; run(m, 1); assert(m.marks(s, 4) == 1 && s[0].dot && w.glow.size() == 1);
        m.set.sweepByKind = true; run(m, 1); assert(m.marks(s, 4) == 2 && !s[0].dot && w.glow.empty());  // drawn by the front end
        m.scene = false; run(m, 1); assert(w.glow.size() == 1);
        m.scene = true; m.set.sweepByKind = false;
        m.set.style = kTint; w.driving = true; run(m, 1); assert(m.marks(s, 4) == 0 && w.glow.empty());
        std::memset(o + 0x20, 0, 8);
        w.driving = false; run(m, 1); assert(m.marks(s, 4) == 1 && s[0].dot);  // no model: just the dot
    }
    {   // blips: the nearest few, made again when their look changes
        reset();
        Senses m(real()); plain(m);
        for (int i = 1; i <= 6; ++i) object(i, float(i), 1);
        m.set.blipMost = 3;
        run(m, 1);
        assert(w.blips.size() == 3);
        const int made = w.nextBlip;
        run(m, 1); assert(w.nextBlip == made);
        m.set.blipSize = 100; run(m, 1); assert(w.blips.size() == 3 && w.nextBlip == made + 3);
        m.set.blipColour = 4; run(m, 1); assert(w.blips.size() == 3 && w.nextBlip == made + 6);
        m.set.blipMost = 40; run(m, 1); assert(w.blips.size() == 6 && w.nextBlip == made + 9);
        m.set.dots = false; run(m, 1); assert(w.blips.empty());
    }
    {   // Focus: sprinting keeps it on unless the player ends it; the highlights stay unless the grey does
        reset();
        Senses m(real()); plain(m);
        object(1, 2, 1);
        focusActive(1, true);
        run(m, 1); assert(!w.keepFocus && w.glow.size() == 1);
        w.sprinting = true; run(m, .1); assert(w.keepFocus);
        m.focusButton = true; run(m, .1); assert(!w.keepFocus);
        m.focusButton = false; run(m, .1); assert(w.keepFocus);
        w.sprinting = false; run(m, 1); assert(!w.keepFocus);
        m.sprintButton = true; run(m, .1); assert(w.keepFocus);
        m.aimButton = true; run(m, .1); assert(!w.keepFocus); m.aimButton = false; run(m, .1);
        m.set.sprint = false; run(m, .1); assert(!w.keepFocus);
        m.set.sprint = true; run(m, .1); assert(w.keepFocus);
        m.set.noTint = false; run(m, 1); assert(w.glow.empty());
        focusActive(1, false); run(m, 1); assert(!w.keepFocus);
    }
    {   // the music: exploring's fade goes when it is to play, one is started when it is to fade; the title's is never doubled
        reset();
        Senses m(real()); plain(m);
        uint64_t& mix = at<uint64_t>(sounds[0], 0x10);
        using S = Senses;
        m.hush(S::kPlays); run(m, 1); m.hush(S::kPlays); assert(!w.mixStops);
        mix = 0x777; m.hush(S::kTitles); m.hush(S::kFades); assert(!w.mixStops && !w.mixStarts);
        m.hush(S::kPlays); m.hush(S::kPlays); assert(w.mixStops == 1 && !mix);
        m.hush(S::kFades); m.hush(S::kFades); assert(w.mixStarts == 1 && !mix);
        m.hush(S::kPlays); m.hush(S::kPlays); assert(w.mixStops == 2);
        m.hush(S::kFades); m.hush(S::kTitles); m.hush(S::kTitles); assert(w.mixStarts == 2 && w.mixStops == 3);
        at<uint64_t>(sounds[0], 0) += 8; mix = 0x777; m.hush(S::kPlays); assert(w.mixStops == 3);  // not that sound
        at<uint64_t>(sounds[0], 0) -= 8; mix = 0;
    }
    {   // the grey: only its two layers' curves are touched, and put back
        reset();
        Senses m(real()); plain(m);
        run(m, 1);
        const auto to = [](int c) { return at<float>(curves, size_t(c) * 0x80 + 0x24); };
        assert(to(0) == 1 && to(1) == 0 && to(2) == 0 && to(3) == 0 && to(4) == 1);
        m.set.noTint = false; run(m, 1);
        for (int c = 0; c < 5; ++c) assert(to(c) == 1);
        at<uint32_t>(layers, 2 * 0x38 + 8) = 9;  // not the effect this knows
        m.set.noTint = true; run(m, 1); assert(to(1) == 1);
        at<uint32_t>(layers, 2 * 0x38 + 8) = 1;
    }
    {   // every switch off: the game is as it was, in and out of Focus
        reset();
        Senses m(real()); plain(m);
        m.set.outlines = m.set.markers = m.set.dots = m.set.fullSpeed = m.set.noLimit = m.set.hold = m.set.sprint = m.set.noTint = false;
        object(1, 2, 1);
        run(m, 1);
        focusActive(1, true);
        run(m, 1, true);
        run(m, 1);
        static Mark mk[4];
        assert(!w.submits && colour()[2] == 1 && !w.writes && !w.on && !w.off && w.blips.empty() && !m.marks(mk, 4));
    }
    {   // speed: full on foot, slow driving by default, slow in fights; the title's own values come back
        reset();
        Senses m(real()); plain(m);
        run(m, 1);
        assert(speed(0) == 0 && speed(1) == 1);  // aiming Focus starts slow
        w.driving = true; run(m, .5); assert(speed(0) == 0 && speed(1) == 0);
        m.set.slowDriving = false; run(m, .5); assert(speed(1) == 1);
        w.driving = false; focusActive(1, true); w.aiming = true; run(m, 1);  // the title says so for Focus's camera
        assert(speed(1) == 1 && m.music() == Senses::kPlays);
        m.set.focusMusic = false; run(m, .1); assert(m.music() == Senses::kTitles); m.set.focusMusic = true;
        m.aimButton = true; run(m, .1); assert(speed(1) == 0 && m.music() == Senses::kFades);
        focusActive(1, false); focusActive(0, true); run(m, .1); assert(speed(0) == 0 && m.music() == Senses::kFades);
        m.aimButton = false; run(m, .5); assert(speed(0) == 1 && speed(1) == 1 && m.music() == Senses::kPlays);  // lowered, that Focus still on
        m.aimButton = true; run(m, .1); assert(speed(0) == 0 && m.music() == Senses::kFades);  // raised again
        m.aimButton = false; run(m, .5); focusActive(0, false); run(m, .1); assert(speed(0) == 0);  // over: the next one starts slow
        m.aimButton = true; focusActive(0, true); run(m, .1); assert(speed(0) == 0);
        m.set.slowMusic = true; run(m, .1); assert(m.music() == Senses::kPlays); m.set.slowMusic = false;
        m.set.slowAiming = false; run(m, .1); assert(speed(0) == 1 && speed(1) == 1 && m.music() == Senses::kPlays);
        m.set.slowAiming = true; m.aimButton = w.aiming = false; focusActive(0, false); run(m, .1); assert(speed(0) == 0 && speed(1) == 1);
        w.driving = true; run(m, 1); assert(speed(0) == 1 && speed(1) == 1);
        w.combat = true; run(m, .5); assert(speed(1) == 0);  // a fight in a car
        w.combat = w.driving = false; run(m, 4); assert(speed(1) == 1);
        m.set.fullSpeed = false; run(m, .5); assert(speed(0) == 0 && speed(1) == 0);
        m.set.fullSpeed = true; at<float>(ability[0], 0x78) = .3f; run(m, .5); assert(speed(0) == .3f);  // someone else's
        at<uint64_t>(ability[1], 0) += 8;  // another ability in the slot
        at<float>(ability[1], 0x78) = 0; run(m, .5); assert(speed(1) == 0);
        at<uint64_t>(ability[1], 0) -= 8;
    }
    {   // time limit
        reset();
        Senses m(real()); plain(m);
        run(m, .5);
        focusActive(1, true);
        auto drain = [&](double s) { for (int i = 0; i < int(s * 30); ++i) { countdown() -= 1.f / 30; m.tick(now, true, false, false); now += 1.0 / 30; } };
        drain(60); assert(countdown() == 30);
        w.driving = true; run(m, .3); drain(5); assert(countdown() < 26);
        w.driving = false; run(m, .3); assert(countdown() == 30);
        w.combat = true; run(m, .3); drain(5); assert(countdown() < 26);
        w.combat = false; run(m, 4); m.set.noLimit = false; drain(5); assert(countdown() < 26);
    }
    {   // hold and tap
        reset();
        Senses m(real()); plain(m);
        run(m, .5);
        auto press = [&](double held, bool toggles) {  // the game switches Focus itself a frame after the press
            m.tick(now, true, true, false); now += .033;
            if (toggles) focusActive(1, !isActive());
            run(m, held, true); run(m, .2);
        };
        press(1, true); assert(!isActive() && w.off == 1);     // held: off on release
        press(.1, true); assert(isActive() && w.off == 1);     // tapped: stays on
        press(1, true); assert(!isActive() && w.off == 1);     // pressed again: the game ended it, nothing to do
        m.set.hold = false; press(1, true); assert(isActive() && w.off == 1);
        focusActive(1, false); run(m, .2);
        run(m, 1, false, true); assert(isActive() && w.on == 1);  // the mod's own button
        run(m, .2); assert(!isActive() && w.off == 2);
    }
    {   // unknown build, changed code, failing calls: off, without writes
        reset();
        object(1, 2, 1);
        Senses none(host);
        run(none, 1);
        img[0x51D0BC0] ^= 1;
        Senses changed(real());
        run(changed, 1);
        img[0x51D0BC0] ^= 1;
        assert(w.submits == 0 && speed(1) == 0);
        w.fail = true;
        Senses failing(real());
        run(failing, 3);
        w.fail = false;
        run(failing, 1);
        assert(w.submits == 0);
    }
    std::puts("core_test: ok");
}
