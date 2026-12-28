// Loads the built PengVIn mod with a fake host and asks what the game's scripts ask.
#include <dlfcn.h>

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

#include "pengvin_mod.h"

namespace {
constexpr uint64_t WAIT = 0xF26BBB12D65832CFull, DAY = 0x3ABB7F5A20D02869ull, SCRIPT = 0xA3D9B69F43D36D80ull, QUALITY = 0x0A6AED2813CDC146ull,
                   TAG = 0xD4CB61185D342A33ull, ATTACHED = 0x40A63F48119529C5ull, SOLD = 0x0D26F145E9363803ull,
                   LOADED = 0xD18C98B6ED2091F2ull, FLAG = 0x376D4AEC811ACEE7ull, STOP = 0x6E17E8E6D54EB2D2ull, BLIP = 0xBF7F4C4E327D05E8ull, UNBLIP = 0xB8555AB50D3C3625ull,
                   HIDDEN = 0x8BA5CC8DCA89ED52ull, BLOCK = 0xF863094301664992ull;
constexpr uint32_t kPhoto = 0x9AF9189B, kHuntable = 0xFD7CB6DF, kDeer = 1, kRabbit = 2, kDog = 3;  // records
std::map<std::string, std::pair<pengvin_config_bool_fn, uintptr_t>> settings;
std::map<uint64_t, pengvin_native_pre_fn> watches;
std::map<uint64_t, uint32_t> peds;  // ped -> record
std::set<uint64_t> attached, loaded, blips, prompts;  // prompts: the ones on screen
int blocked = 0;
// The photo script's object, its dictionary and records, laid out as in the game.
alignas(16) uint8_t object[0x400], dictionary[0x60], entries[40 + 32 * 7], records[7][0x40];
template <class T> T& at(uint8_t* p, size_t off) { return *reinterpret_cast<T*>(p + off); }
uint64_t addr(const void* p) { return reinterpret_cast<uintptr_t>(p); }
uint32_t& state() { return at<uint32_t>(object, 8 + 636); }
int tracked = 0;
void track(uint64_t ped, uint32_t flags) {
    uint8_t* e = entries + 40 + 32 * tracked;
    at<int32_t>(e, 0) = 77, at<int32_t>(e, 4) = -1, at<uint64_t>(e, 8) = ped, at<uint64_t>(e, 16) = 9, at<uint64_t>(e, 24) = addr(records[tracked]);
    at<uint32_t>(records[tracked], 12) = uint32_t(700 + tracked), at<uint32_t>(records[tracked], 16) = uint32_t(500 + tracked), at<uint32_t>(records[tracked], 20) = flags;
    blips.insert(500 + tracked);
    at<int32_t>(dictionary, 24) = ++tracked;
}
std::string lastLog;
uint32_t script = 0;
pengvin_config_choice_fn icons = nullptr;
bool refuse = false, photoScript = false;  // photoScript: it is running, so its icons and prompts are known

pengvin_config_id_t regBool(uintptr_t, pengvin_utf8_t key, pengvin_utf8_t, pengvin_utf8_t, bool def, pengvin_config_bool_fn fn, uintptr_t user) {
    assert(def);
    settings[std::string(reinterpret_cast<const char*>(key.data), key.len)] = {fn, user};
    return pengvin_config_id_t(settings.size());
}
void logFn(uintptr_t, pengvin_log_level_t, pengvin_utf8_t m) {
    lastLog.assign(reinterpret_cast<const char*>(m.data), m.len);
    std::printf("log: %s\n", lastLog.c_str());
}
uint64_t watch(uintptr_t, const pengvin_native_watch_desc_t* d) {
    assert(d->size == sizeof *d && d->pre && !d->post);
    if (refuse) return 0;
    watches[d->hash] = d->pre;
    return watches.size();
}
// The game's own answers.
bool invoke(uint64_t id, const uint64_t* a, size_t n, uint64_t* r, size_t cap) {
    uint64_t v = 0;
    if (id == SCRIPT) v = script;
    else if (id == DAY) v = 14;
    else if (id == WAIT) assert(n == 2), v = 1;
    else if (id == QUALITY) assert(n == 2), v = peds.at(a[0]);
    else if (id == TAG) assert(n == 2), v = uint32_t(a[0]) == kHuntable ? a[1] == kDeer || a[1] == kRabbit : uint32_t(a[0]) == kPhoto && a[1] == kDeer;
    else if (id == ATTACHED) assert(n == 2 && a[1] == 9), v = 0xAB00u | attached.count(a[0]);  // only the low byte counts
    else if (id == LOADED) assert(n == 2 && a[1] == 9), v = 0xAB00u | loaded.count(a[0]);
    else if (id == FLAG) assert(n == 3), v = 0;
    else if (id == BLIP) v = photoScript && blips.count(a[0]);
    else if (id == UNBLIP) assert(photoScript &&a[0] % 16 == 0 && blips.erase(*reinterpret_cast<uint32_t*>(a[0])) == 1);
    else if (id == STOP) v = 0;
    else if (id == HIDDEN) assert(n == 1), assert(photoScript), v = 0xAB00u | !prompts.count(a[0]);
    else if (id == BLOCK) assert(n == 3 && a[0] == 0 && a[1] == 1291350480u && a[2] == 1), ++blocked;
    else assert(!"unexpected native");
    if (cap) r[0] = v;
    return true;
}
uint64_t call(uint64_t id, const uint64_t* a = nullptr, uint32_t n = 0) {
    uint64_t r[2] = {0, 0};
    photoScript = id == WAIT;
    if (!watches.count(id) || !watches[id](0, id, a, n, r)) invoke(id, a, n, r, 2);
    photoScript = false;
    return r[0];
}
void set(const char* key, bool on) { auto& s = settings.at(key); s.first(s.second, 0, on); }
bool wait(uint32_t which) { static uint64_t stack[256]; stack[122] = addr(object); const uint64_t a[2] = {0xFFFFFFFF00000000ull | which, addr(stack + 128)}; return call(WAIT, a, 2); }
bool photo(uint64_t ped) {  // as the photo script does
    const uint64_t p[2] = {ped, 9}, a[2] = {kPhoto, call(QUALITY, p, 2)};
    return call(TAG, a, 2);
}
// The counter's own sum: the day's count in the low bits, half the price from the fourth on.
int counter = 0;
int counterPrice(int price) {
    const int today = int(call(DAY)) << 4;
    const int count = (counter & ~15) == today ? counter & 15 : 0;
    counter = int(call(DAY)) << 4 | (count < 15 ? count + 1 : 15);
    return count >= 3 ? price / 2 : price;
}
}  // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    assert(lib);
    auto entry = reinterpret_cast<pengvin_mod_entry_fn>(dlsym(lib, "pengvin_mod_entry"));
    assert(entry);
    pengvin_host_api_t host{};
    host.abi_version = PENGVIN_MOD_ABI_VERSION;
    host.size = sizeof host;
    host.log = logFn;
    host.config.register_bool = regBool;
    host.config.get_bool = [](uintptr_t, pengvin_config_id_t) { return true; };
    host.config.register_choice = [](uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t, const pengvin_utf8_t*, size_t n, uint32_t def, pengvin_config_choice_fn fn, uintptr_t) {
        assert(n == 3 && def == 1); icons = fn; return pengvin_config_id_t(99); };
    host.config.get_choice = [](uintptr_t, pengvin_config_id_t) { return 1u; };
    host.natives.invoke = invoke;
    host.memory.read = [](uintptr_t p, uint8_t* out, size_t n) { std::memcpy(out, reinterpret_cast<void*>(p), n); return true; };
    host.memory.write = [](uintptr_t p, const uint8_t* in, size_t n) { assert(p == addr(&state()) && n == 4); std::memcpy(reinterpret_cast<void*>(p), in, n); return true; };
    pengvin_mod_callbacks_t cb{};
    cb.size = sizeof cb;
    assert(!entry(&host, &cb));  // a PengVIn that can't watch natives
    host.native_watch.watch = watch;
    assert(entry(&host, &cb) && watches.empty() && settings.size() == 6 && icons);  // another title build: off
    host.title_timestamp = 0x6AF783D4u;
    host.title_image_size = 0x0B06D000u;
    refuse = true;
    assert(entry(&host, &cb) && watches.empty());
    refuse = false;
    assert(entry(&host, &cb) && watches.size() == 7 && cb.tick);

    assert(!wait(0x92D905B6) && wait(0x12345678));  // only his
    set("no_wait", false); assert(wait(0x92D905B6)); set("no_wait", true);

    peds = {{100, kDeer}, {101, kRabbit}, {102, kDog}};
    assert(photo(100) && photo(101) && !photo(102));
    attached = {100, 101}; assert(photo(100) && !photo(101)); attached.clear();  // the game's own answer
    set("small", false); assert(photo(100) && !photo(101)); set("small", true);
    set("enabled", false); assert(wait(0x92D905B6) && photo(100) && !photo(101)); set("enabled", true);
    const uint64_t other[2] = {0x3A0EB4FD, kRabbit}; assert(!call(TAG, other, 2));  // other questions are the game's

    assert(call(DAY) == 14);  // for every other script
    script = 0xE4553628;
    for (int i = 0; i < 12000; ++i) assert(counterPrice(100) == 100);
    set("enabled", false); assert(call(DAY) == 14); set("enabled", true);
    set("full_price", false);
    counter = 0;
    int paid = 0;
    for (int i = 0; i < 6; ++i) paid += counterPrice(100);
    assert(paid == 450 && call(DAY) == 14);  // as in the game

    // the photo script: sent photos wait for their pickup, and the next one doesn't
    script = 0xA4DA4D5B;
    at<uint64_t>(object, 8 + 616) = addr(dictionary), at<uint64_t>(dictionary, 16) = addr(entries), at<int32_t>(entries, 8) = 7, at<int32_t>(entries, 16) = 32;
    const auto stop = [] { const uint64_t a = addr(object) + 8 + 696; call(STOP, &a, 1); };
    const auto sent = [](uint64_t ped) { const uint64_t a[3] = {ped, 9, 766}; return call(FLAG, a, 3) != 0; };
    const auto run = [&] { for (int i = 0; i < 20; ++i) { const uint64_t a[2] = {0x92D905B6, 0}; call(WAIT, a, 2); cb.tick(cb.user, uint32_t(i), 1.0 / 30, true); } };
    track(100, 2), track(101, 0);
    int32_t& timer = at<int32_t>(object, 8 + 696);
    stop(); run(); assert(state() == 1);  // settings changed before it was found
    state() = 1u << 22 | 1u << 21, at<uint64_t>(object, 8 + 680) = 100, timer = 5;
    stop(); run(); assert(state() == (1u << 22 | 1u << 21));  // he hasn't answered yet
    at<uint64_t>(object, 8 + 680) = 0; run(); assert(state() >> 22 & 1);
    timer = 0; set("no_wait", false); run(); assert(state() >> 22 & 1); set("no_wait", true);
    set("enabled", false); run(); assert(state() >> 22 & 1); set("enabled", true);
    run(); assert(state() == (1u << 21 | 1));
    // the script has ended: its memory isn't touched, not even once another one asks about the wait
    state() = 1u << 22; for (int i = 0; i < 100; ++i) cb.tick(cb.user, 0, 1.0 / 30, true);
    run(); assert(state() == 1u << 22);
    static uint64_t elsewhere[256]; { const uint64_t a = addr(elsewhere) + 696; call(STOP, &a, 1); } run(); assert(state() == 1u << 22);  // another script's timer
    // in a vehicle: no icon and no offer; taken out: offered again
    cb.tick(cb.user, 0, 1, false);  // loading: the list is found again by the next question
    state() = 0; loaded = {101}; run(); assert(blips.size() == 2);
    for (int i = 0; i < 16; ++i) wait(0x92D905B6);
    run(); assert(blips.size() == 1 && blips.count(500) && sent(101) && !sent(100) && !state());
    loaded.clear(); run(); assert(state() == 1 && !sent(101));
    // the icon choice, and everything off: the script makes its icons again after a change
    const auto again = [&] { state() = 0; blips = {500, 501}; };
    again(); icons(0, 99, 2); run(); assert(blips.empty() && state() == 1);
    again(); run(); assert(blips.empty() && !state());
    again(); loaded = {101}; icons(0, 99, 0); run(); assert(blips.size() == 2 && state() == 1 && !sent(101));
    icons(0, 99, 1); run(); assert(blips.size() == 1 && sent(101));
    again(); set("enabled", false); run(); assert(blips.size() == 2 && state() == 1 && !sent(101));
    set("enabled", true); loaded.clear(); again(); run(); state() = 0;
    // the phone's button is off on every frame a prompt is up, but not for a sent one (700)
    const auto blocks = [&] { blocked = 0; run(); return blocked; };
    assert(blocks() == 0); prompts = {700}; assert(blocks() == 0); prompts = {701}; assert(blocks() == 20);
    set("no_phone", false); assert(blocks() == 0); set("no_phone", true);
    set("enabled", false); assert(blocks() == 0); set("enabled", true); prompts.clear(); assert(blocks() == 0); state() = 0;
    // a sixth one isn't offered while one of the five isn't paid
    track(103, 0), track(104, 0); assert(!sent(200)); track(105, 0); assert(sent(200) && !sent(105));
    set("keep_unpaid", false); assert(!sent(200)); set("keep_unpaid", true); set("enabled", false); assert(!sent(200)); set("enabled", true);
    at<uint32_t>(records[0], 20) = 0; assert(!sent(200));
    at<int32_t>(entries, 16) = 24; assert(!sent(200)); run();  // not the layout this knows: left alone

    const uint64_t sale[6] = {1, 9, 101, 9, 85, 0};
    uint64_t r[2] = {7, 7};
    assert(!watches[SOLD](0, SOLD, sale, 6, r) && lastLog == "Bret Buys It All: sold by photo for $85");
    std::printf("pengvin_load_test: ok\n");
    return 0;
}
