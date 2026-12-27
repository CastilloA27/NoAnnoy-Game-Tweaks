// Leonida Senses for PengVIn: a native mod (ABI v1). Settings: Pause > PengVIn > Mods > Leonida Senses.
#include <cstddef>
#include <cstring>
#include <ctime>

#include "pengvin_mod.h"
#include "senses_core.h"

namespace {

using senses::Marker;

constexpr uint32_t kTitleTimestamp = 0x6AF783D4u, kTitleImageSize = 0x0B06D000u;  // title build 1.0.2.1
constexpr uint32_t kChord = PENGVIN_PAD_LEFT_THUMB | PENGVIN_PAD_RIGHT_THUMB;

const pengvin_host_api_t* g_host = nullptr;
senses::Senses* g_mod = nullptr;
pengvin_action_id_t g_hold = 0;
double g_now = 0;

// The last tick's markers, handed from the script thread to the overlay's.
struct Shared {
    char lock = 0;
    int count = 0;
    double at = 0;
    Marker list[senses::Senses::kMaxMarkers];
} g_shared;
struct Lock {
    Lock() { while (__atomic_test_and_set(&g_shared.lock, __ATOMIC_ACQUIRE)) __builtin_ia32_pause(); }
    ~Lock() { __atomic_clear(&g_shared.lock, __ATOMIC_RELEASE); }
};

double wallClock() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}

bool callNative(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc) {
    uint64_t scratch[2];
    return g_host->natives.invoke(id, args, argc, ret ? ret : scratch, ret ? retc : 0);
}
bool readTitle(uintptr_t addr, void* out, size_t len) { return g_host->memory.read(addr, static_cast<uint8_t*>(out), len); }
bool writeTitle(uintptr_t addr, const void* data, size_t len) {
    return g_host->memory.write(addr, static_cast<const uint8_t*>(data), len);
}
bool callTitle(uintptr_t func, const uint64_t* args, size_t argc, uint64_t* rax) {
    uint32_t signal = 0;
    return g_host->memory.call_win64(func, args, argc, rax, &signal) && signal == 0;
}

struct Query {
    uintptr_t func;
    alignas(16) float center[4];
    float radius;
    void** out;
    int cap, count;
};
void runQuery(uintptr_t arg) {
    auto& q = *reinterpret_cast<Query*>(arg);
    using Fn = void(__attribute__((ms_abi))*)(const float*, float, int*, int, void**, int);
    reinterpret_cast<Fn>(q.func)(q.center, q.radius, &q.count, q.cap, q.out, 0x10);  // 0x10: objects
}
int queryObjects(uintptr_t func, const float center[4], float radius, void** out, int cap) {
    Query q{func, {center[0], center[1], center[2], center[3]}, radius, out, cap, 0};
    uint32_t signal = 0;
    uintptr_t at = 0;
    const auto& m = g_host->memory_ext;
    if (!m.run_guarded(m.ctx, runQuery, reinterpret_cast<uintptr_t>(&q), &signal, &at) || signal) return -1;
    return q.count < 0 ? 0 : q.count > cap ? cap : q.count;
}

pengvin_utf8_t utf8(const char* s) { return {reinterpret_cast<const uint8_t*>(s), std::strlen(s)}; }
void log(const char* text) { g_host->log(g_host->ctx, PENGVIN_LOG_INFO, utf8(text)); }

void onBool(uintptr_t user, pengvin_config_id_t, bool value) noexcept { *reinterpret_cast<bool*>(user) = value; }
void onInt(uintptr_t user, pengvin_config_id_t, int64_t value) noexcept { *reinterpret_cast<int*>(user) = int(value); }
void onHold(uintptr_t, pengvin_action_id_t) noexcept {}  // polled instead: it is a hold

void onTick(uintptr_t, uint32_t, double dt, bool ready) noexcept {
    g_now += dt;
    bool chord = false;
    for (uint32_t slot = 0; slot < 4 && !chord; ++slot) {
        pengvin_pad_t pad{};
        chord = g_host->input.pad_state(slot, &pad) && (pad.buttons & kChord) == kChord;
    }
    const bool key = g_hold && g_host->actions_ext.is_down(g_host->actions_ext.ctx, g_hold);
    g_mod->tick(g_now, ready, chord, key);
    Marker list[senses::Senses::kMaxMarkers];
    const int n = g_mod->markers(list, senses::Senses::kMaxMarkers);
    Lock lock;
    std::memcpy(g_shared.list, list, size_t(n) * sizeof(Marker));
    g_shared.count = n;
    g_shared.at = wallClock();
}

void onOverlay(uintptr_t, const pengvin_overlay_t* s) noexcept {
    if (!s || s->size < offsetof(pengvin_overlay_t, circle) + sizeof s->circle || !s->circle) return;
    Marker list[senses::Senses::kMaxMarkers];
    int n = 0;
    {
        Lock lock;
        if (wallClock() - g_shared.at < 0.15) n = g_shared.count;  // paused or loading: nothing new, so nothing shown
        std::memcpy(list, g_shared.list, size_t(n) * sizeof(Marker));
    }
    static constexpr float kColour[senses::kKinds][3] = {{1, 1, 1}, {.42f, .95f, .55f}, {.76f, .5f, 1}, {1, .82f, .35f}, {1, .42f, .36f}};
    const float r = s->height * .0032f;
    for (int i = 0; i < n; ++i) {
        const Marker& m = list[i];
        const float* c = kColour[m.kind];
        const float x = m.x * s->width, y = m.y * s->height;
        s->circle(s->ctx, x, y, r * 1.7f, 0, 0, 0, .35f * m.alpha, 0);
        s->circle(s->ctx, x, y, r, c[0], c[1], c[2], .85f * m.alpha, 0);
    }
}

void addBool(const char* key, const char* label, const char* text, bool& value) {
    const auto& c = g_host->config;
    const auto id = c.register_bool(c.ctx, utf8(key), utf8(label), utf8(text), value, onBool, reinterpret_cast<uintptr_t>(&value));
    if (id) value = c.get_bool(c.ctx, id);
}
void addInt(const char* key, const char* label, const char* text, int lo, int hi, int step, int& value) {
    const auto& c = g_host->config;
    const auto id = c.register_int(c.ctx, utf8(key), utf8(label), utf8(text), value, lo, hi, step, onInt, reinterpret_cast<uintptr_t>(&value));
    if (id) value = int(c.get_int(c.ctx, id));
}

}  // namespace

// Called by the exported pengvin_mod_entry (lib.rs).
extern "C" bool mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION ||
        host->size < offsetof(pengvin_host_api_t, memory_ext) + sizeof(pengvin_memory_ext_api_t) ||
        callbacks->size < sizeof(pengvin_mod_callbacks_t))
        return false;
    g_host = host;
    const bool build = host->title_timestamp == kTitleTimestamp && host->title_image_size == kTitleImageSize;
    static senses::Senses mod({callNative, readTitle, writeTitle, callTitle, queryObjects, build ? host->title_base : 0, log});
    g_mod = &mod;
    senses::Settings& s = mod.set;

    addBool("outlines", "Outlines without Focus", "Outlines nearby loot, doors and usable things, in Focus's colours, while Focus is off. "
            "Never in a fight, a cutscene or a vehicle.", s.outlines);
    addInt("brightness", "Outline brightness", "In percent of Focus's own. Fainter with distance.", 10, 100, 10, s.brightness);
    addInt("range", "Loot range", "How far loot is shown, in metres. Doors and usable things show within 12 m at most.", 5, 50, 5, s.range);
    addBool("usable", "Show doors and usable things", "White, as in Focus.", s.show[senses::kUsable]);
    addBool("cash", "Show cash", "Green.", s.show[senses::kCash]);
    addBool("drugs", "Show drugs", "Purple.", s.show[senses::kDrugs]);
    addBool("valuables", "Show valuables", "Jewellery, collectibles and the like.", s.show[senses::kValuables]);
    addBool("weapons", "Show weapons", "Weapons lying around, in red. Never the ones people hold.", s.show[senses::kWeapons]);
    addBool("markers", "Loot markers", "A small dot on screen over each piece of loot, also through walls.", s.markers);
    addBool("dots", "Loot on the minimap", "Up to 10 small dots.", s.dots);
    addBool("full_speed", "Focus at full speed", "No slow motion in Focus outside fights. Fights keep it.", s.fullSpeed);
    addBool("slow_driving", "Slow motion when driving", "Focus still slows time while you drive.", s.slowDriving);
    addBool("no_limit", "No Focus time limit", "Focus stays on until you end it, instead of 30 seconds. Fights, and driving in slow motion, keep the limit.", s.noLimit);
    addBool("hold", "Hold L3 + R3 for Focus", "Hold both sticks in and Focus ends when you let go. A quick press still switches it on or off.", s.hold);

    pengvin_action_desc_t hold{};
    hold.size = sizeof hold;
    hold.id = PENGVIN_UTF8_LIT("hold_focus");
    hold.label = PENGVIN_UTF8_LIT("Hold for Focus");
    hold.description = PENGVIN_UTF8_LIT("Focus is on for as long as this is held. Not set by default.");
    hold.consume = true;
    hold.callback = onHold;
    g_hold = host->actions.register_action(host->actions.ctx, &hold);

    callbacks->tick = onTick;
    callbacks->overlay = onOverlay;
    log(build ? "Leonida Senses " MOD_VERSION " loaded (game build 1.0.2.1)"
              : "Leonida Senses " MOD_VERSION " loaded, but this isn't game build 1.0.2.1: it stays off");
    return true;
}
