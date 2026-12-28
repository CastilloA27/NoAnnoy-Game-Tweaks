// Leonida Senses for PengVIn: a native mod (ABI v1). Settings: Pause > PengVIn > Mods > Leonida Senses.
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "outline_gpu.h"
#include "pengvin_mod.h"
#include "senses_core.h"

namespace {


constexpr uint32_t kTitleTimestamp = 0x6AF783D4u, kTitleImageSize = 0x0B06D000u;  // title build 1.0.2.1
constexpr uint32_t kChord = PENGVIN_PAD_LEFT_THUMB | PENGVIN_PAD_RIGHT_THUMB;

const pengvin_host_api_t* g_host = nullptr;
senses::Senses* g_mod = nullptr;
pengvin_action_id_t g_hold = 0;
double g_now = 0;

// The last tick's marks, handed from the script thread to the one that draws.
struct Shared {
    char lock = 0;
    int count = 0;
    double at = 0;
    senses::Mark list[senses::Senses::kMaxMarks];
    senses::Body bodies[senses::Senses::kMaxBodies];
    int bodyCount = 0;
    // The settings it draws by, as they were then.
    uint32_t style = 0, lineColour = 0;
    bool sweepByKind = false;
    int brightness = 0, thickness = 1;
} g_shared;
double g_drawn = -1e9;  // when the title last gave us a frame to draw into
std::atomic<bool> g_refused{false};

// White, gold, blue, green, red, and for outlines a colour by kind.
constexpr float kPalette[5][3] = {{1, 1, 1}, {1, .72f, .25f}, {.3f, .65f, 1}, {.35f, .95f, .5f}, {1, .35f, .3f}};
uint32_t g_sweepColour = 5, g_lineColour = 5;  // by kind
int g_thickness = 3;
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
// Ending exploring Focus. With an ability that isn't on, the title has nothing to end.
constexpr uintptr_t kEndFocus = 0x27FB790;
constexpr uint8_t kEndFocusHead[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20};  // whole instructions
// While exploring Focus is on, the title caps the player at 1.25 every frame: 1 is a walk, 2 a run, 3 a sprint. It asks the
// ability for its ped first, and one without a ped has nothing to cap.
constexpr uintptr_t kWalkOnly = 0x27FD3E0;
constexpr uint8_t kWalkOnlyHead[] = {0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x81, 0x08, 0x01, 0x00, 0x00};
uint64_t g_mayRun = 0;
uint64_t g_keepFocus = 0, g_refusedFrom = 0;
alignas(16) uint8_t g_nothing[0x200];
constexpr uintptr_t kReasons = 0x2804C1E;  // where the title looks for a reason to end it, sprinting among them. All else goes: the player's press, aiming
void beforeEndFocus(uintptr_t, pengvin_regs_t* r) noexcept {
    if (r->ret != g_host->title_base + kReasons) return;
    __atomic_store_n(&g_refusedFrom, r->ret, __ATOMIC_RELAXED);
    r->rcx = reinterpret_cast<uintptr_t>(g_nothing);
}
void beforeWalkOnly(uintptr_t, pengvin_regs_t* r) noexcept { r->rcx = reinterpret_cast<uintptr_t>(g_nothing); }
// While the player's Focus sounds, the title's audio turns the music down to nothing (told 0: sounding, 1: not).
constexpr uintptr_t kMusicAsk = 0x35B6ED, kMusicSet = 0x35B7D0;
uint64_t g_music = 0;
uint32_t g_wantMusic = 0;
void beforeMusic(uintptr_t, pengvin_regs_t* r) noexcept {
    const auto want = senses::Senses::Music(__atomic_load_n(&g_wantMusic, __ATOMIC_RELAXED));
    if (want == senses::Senses::kPlays) r->rcx = 1;
    if (g_mod) g_mod->hush(want);
}
void onChoice(uintptr_t user, pengvin_config_id_t, uint32_t value) noexcept {
    *reinterpret_cast<uint32_t*>(user) = value;
    std::memcpy(g_mod->set.sweep, kPalette[g_sweepColour < 5 ? g_sweepColour : 1], sizeof g_mod->set.sweep);
    g_mod->set.sweepByKind = g_sweepColour == 5;
}
void onHold(uintptr_t, pengvin_action_id_t) noexcept {}  // polled instead: it is a hold

// The mouse buttons held: is_key_down only knows the keyboard. A host before ABI 1.6 tells of them as they change.
std::atomic<uint8_t> g_mouse{0};
bool onMouse(uintptr_t, uint8_t buttons, int32_t, int32_t, int32_t) noexcept {
    g_mouse.store(buttons, std::memory_order_relaxed);
    return false;
}
bool canAskMouse() {
    return g_host->size >= offsetof(pengvin_host_api_t, input_more) + sizeof(pengvin_input_more_api_t) && g_host->input_more.mouse_buttons;
}
uint32_t mouseButtons() {
    return canAskMouse() ? g_host->input_more.mouse_buttons(g_host->input_more.ctx) : g_mouse.load(std::memory_order_relaxed);
}

void onTick(uintptr_t, uint32_t, double dt, bool ready) noexcept {
    g_now += dt;
    bool chord = false;
    for (uint32_t slot = 0; slot < 4 && !chord; ++slot) {
        pengvin_pad_t pad{};
        chord = g_host->input.pad_state(slot, &pad) && (pad.buttons & kChord) == kChord;
    }
    const bool key = g_hold && g_host->actions_ext.is_down(g_host->actions_ext.ctx, g_hold);
    // Sprinting is L3 or A, or Shift; the title may act on it before this tick, so moving is enough. R3 (with L3) and
    // Caps Lock end Focus.
    const auto down = [](uint8_t vk) { return g_host->input.is_key_down && g_host->input.is_key_down(vk); };
    g_mod->sprintButton = down(PENGVIN_VK_SHIFT) || down('W') || down('A') || down('S') || down('D');
    g_mod->focusButton = down(0x14);
    g_mod->aimButton = mouseButtons() & PENGVIN_MOUSE_RIGHT;
    for (uint32_t slot = 0; slot < 4; ++slot) {
        pengvin_pad_t pad{};
        if (!g_host->input.pad_state(slot, &pad)) continue;
        const bool moving = pad.left_x * pad.left_x + pad.left_y * pad.left_y > .1f;
        g_mod->sprintButton = g_mod->sprintButton || moving || (pad.buttons & (PENGVIN_PAD_A | PENGVIN_PAD_LEFT_THUMB));
        g_mod->aimButton = g_mod->aimButton || pad.left_trigger > .2f;
        g_mod->focusButton = g_mod->focusButton || (pad.buttons & PENGVIN_PAD_RIGHT_THUMB);
    }
    __atomic_store_n(&g_mayRun, uint64_t(g_mod->set.sprint), __ATOMIC_RELAXED);
    __atomic_store_n(&g_wantMusic, uint32_t(ready ? g_mod->music() : senses::Senses::kTitles), __ATOMIC_RELAXED);
    if (ready) __atomic_store_n(&g_music, uint64_t(1), __ATOMIC_RELAXED);
    static bool told = false;
    if (const uint64_t from = __atomic_load_n(&g_refusedFrom, __ATOMIC_RELAXED); from && !told) {
        told = true;
        char text[96];
        std::snprintf(text, sizeof text, "Leonida Senses: Focus kept on while sprinting (asked to end from +0x%zX)", size_t(from - g_host->title_base));
        log(text);
    }
    {
        Lock lock;
        g_mod->scene = !g_refused && wallClock() - g_drawn < 1;
    }
    g_mod->tick(g_now, ready, chord, key);
    static senses::Mark list[senses::Senses::kMaxMarks];
    const int n = g_mod->marks(list, senses::Senses::kMaxMarks);
    static senses::Body bodies[senses::Senses::kMaxBodies];
    const int bodyCount = g_mod->bodies(bodies, senses::Senses::kMaxBodies);
    Lock lock;
    std::memcpy(g_shared.bodies, bodies, size_t(bodyCount) * sizeof *bodies);
    g_shared.bodyCount = bodyCount;
    std::memcpy(g_shared.list, list, size_t(n) * sizeof *list);
    g_shared.count = n;
    g_shared.at = wallClock();
    const auto& s = g_mod->set;
    g_shared.style = s.style, g_shared.lineColour = g_lineColour, g_shared.sweepByKind = s.sweepByKind;
    g_shared.brightness = s.brightness, g_shared.thickness = g_thickness;
}

// The viewport the title is drawing: it has one for the frame being made and one for the frame being drawn.
constexpr uintptr_t kViewports = 0xA94BBB0, kViewportStride = 0x730, kDrawnViewport = 0xA210D14;
constexpr uintptr_t kViewInverse = 0xC0, kProjection = 0x2C0;  // row vectors: axes then place; scales, jitter, near
bool readView(outline::View& v) {
    uint32_t which = 0;
    float m[4][4], p[4][4];
    const uintptr_t base = g_host->title_base;
    if (!readTitle(base + kDrawnViewport, &which, 4) || which > 1) return false;
    const uintptr_t at = base + kViewports + which * kViewportStride;
    if (!readTitle(at + kViewInverse, m, sizeof m) || !readTitle(at + kProjection, p, sizeof p)) return false;
    for (int k = 0; k < 3; ++k) {
        const float l = m[k][0] * m[k][0] + m[k][1] * m[k][1] + m[k][2] * m[k][2];
        if (!(l > .98f && l < 1.02f)) return false;
        std::memcpy(v.axes[k], m[k], sizeof v.axes[k]);
    }
    std::memcpy(v.at, m[3], sizeof v.at);
    v.sx = p[0][0], v.sy = p[1][1], v.jx = p[2][0], v.jy = p[2][1], v.near = -p[3][2];
    return v.sx > .1f && v.sy > .1f && p[2][3] == -1 && v.near > 1e-3f && v.near < 1;
}

// On the title's drawing thread, before its upscaler, its HUD and its menus.
void onScene(uintptr_t, const pengvin_pre_upscale_frame_t* f) noexcept {
    if (!f || f->size < sizeof *f || g_refused) return;
    static senses::Mark list[senses::Senses::kMaxMarks];
    static senses::Body bodies[senses::Senses::kMaxBodies];
    static outline::Thing things[senses::Senses::kMaxMarks * 2];  // a sweep and an outline each
    int n = 0, brightness, thickness;
    uint32_t style, line;
    bool byKind;
    {
        Lock lock;
        const double now = wallClock();
        g_drawn = now;
        if (now - g_shared.at < .15) n = g_shared.count;  // paused or loading: nothing new, so nothing shown
        std::memcpy(list, g_shared.list, size_t(n) * sizeof *list);
        std::memcpy(bodies, g_shared.bodies, size_t(g_shared.bodyCount) * sizeof *bodies);
        style = g_shared.style, line = g_shared.lineColour, byKind = g_shared.sweepByKind;
        brightness = g_shared.brightness, thickness = g_shared.thickness;
    }
    outline::View view;
    if (!n || !readView(view)) return;
    static constexpr float kColour[senses::kKinds][3] = {{1, 1, 1}, {.2f, .9f, .3f}, {.55f, .25f, 1}, {1, .65f, .15f}, {1, .15f, .1f}, {.2f, .65f, 1}};
    const uint32_t flags = style == senses::kTint ? uint32_t(outline::kTint) : style == senses::kOutlineTint ? outline::kOutline | outline::kTint : uint32_t(outline::kOutline);
    const bool sweeps = byKind && (style == senses::kSweep || style == senses::kSweepOutline);
    const float phase = float(std::fmod(wallClock(), 2.2) / 2.2 * 1.8 - .3);  // across in 1.2 s, then a pause
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const senses::Mark& m = list[i];
        outline::Thing& t = things[count++];
        std::memcpy(t.axes, m.axes, sizeof t.axes);
        std::memcpy(t.at, m.at, sizeof t.at);
        std::memcpy(t.lo, m.lo, sizeof t.lo);
        std::memcpy(t.hi, m.hi, sizeof t.hi);
        std::memcpy(t.grow, m.grow, sizeof t.grow);
        std::memcpy(t.up, m.up, sizeof t.up);
        t.floor = m.floor;
        std::memcpy(t.colour, m.dot || line > 4 ? kColour[m.kind] : kPalette[line], sizeof t.colour);
        t.strength = m.alpha;
        t.flags = m.dot ? uint32_t(outline::kDot) : flags;
        t.body = nullptr, t.parts = 0;
        const bool shaped = !m.dot && m.body >= 0;
        if (shaped) t.flags |= outline::kBody, t.body = bodies[m.body].ends, t.parts = bodies[m.body].parts;
        if (!sweeps || m.dot) continue;
        outline::Thing& s = style == senses::kSweep ? t : things[count++];
        s = t;
        std::memcpy(s.colour, kColour[m.kind], sizeof s.colour);
        s.strength = m.alpha * float(brightness) / 100;
        s.flags = outline::kSweep | (shaped ? uint32_t(outline::kBody) : 0);
        s.phase = phase;
    }
    const bool ok = outline::draw(*f, view, things, count, float(thickness));
    static bool said = false;
    if (!said || !ok) {
        said = true;
        char text[128];
        std::snprintf(text, sizeof text, "Leonida Senses: outlines are drawn into the scene (%ux%u)", f->color_width, f->color_height);
        if (!ok) std::snprintf(text, sizeof text, "Leonida Senses: no outlines, only the light sweep: %s", outline::problem());
        log(text);
    }
    if (!ok) g_refused = true;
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

template <size_t N>
void addChoice(const char* key, const char* label, const char* text, const char* const (&names)[N], uint32_t& value) {
    pengvin_utf8_t options[N];
    for (size_t i = 0; i < N; ++i) options[i] = utf8(names[i]);
    const auto& c = g_host->config;
    const auto id = c.register_choice(c.ctx, utf8(key), utf8(label), utf8(text), options, N, value, onChoice, reinterpret_cast<uintptr_t>(&value));
    if (id) onChoice(reinterpret_cast<uintptr_t>(&value), id, c.get_choice(c.ctx, id));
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
    static senses::Senses mod({callNative, readTitle, writeTitle, callTitle, queryObjects, build ? host->title_base : 0, log, &g_keepFocus});
    if (build && !host->hooks.stage_entry(host->hooks.ctx, host->title_base + kEndFocus, kEndFocusHead, sizeof kEndFocusHead, beforeEndFocus, nullptr, 0, &g_keepFocus))
        log("Leonida Senses: another mod has the end of Focus: sprinting ends it, as usual");
    if (build && !host->hooks.stage_entry(host->hooks.ctx, host->title_base + kWalkOnly, kWalkOnlyHead, sizeof kWalkOnlyHead, beforeWalkOnly, nullptr, 0, &g_mayRun))
        log("Leonida Senses: another mod has Focus's walking speed: no running in Focus, as usual");
    if (build && !host->hooks.stage_call(host->hooks.ctx, host->title_base + kMusicAsk, host->title_base + kMusicSet, beforeMusic, nullptr, 0, &g_music, false))
        log("Leonida Senses: another mod has Focus's hush: it silences the music, as usual");
    g_mod = &mod;
    senses::Settings& s = mod.set;

    addBool("outlines", "Highlight without Focus", "Shows nearby loot, doors and usable things while Focus is off, in the style below. "
            "Never in a fight, a cutscene or a vehicle.", s.outlines);
    static constexpr const char* kStyleNames[] = {"Light sweep", "Thin outline", "Tint", "Outline and tint", "Sweep and outline"};
    static constexpr const char* kSweepNames[] = {"White", "Gold", "Blue", "Green", "Red", "By kind"};
    static constexpr const char* kLineNames[] = {"White", "Gold", "Blue", "Green", "Red", "By kind"};
    static_assert(sizeof kStyleNames / sizeof *kStyleNames == senses::kStyles);
    addChoice("style", "Highlight style", "Outlines and tints follow the thing's shape, and are hidden by what is in front of it. They need an upscaler on; without one you get the light sweep.", kStyleNames, s.style);
    addChoice("line_colour", "Outline colour", "For outlines and tints.", kLineNames, g_lineColour);
    addInt("thickness", "Outline thickness", "", 1, 6, 1, g_thickness);
    addChoice("sweep_colour", "Sweep colour", "For the light sweep. By kind: cash green, drugs purple, valuables orange, weapons red, animal carcasses blue, the rest white. It needs an upscaler on; without one it is gold.", kSweepNames, g_sweepColour);
    addInt("brightness", "Sweep brightness", "In percent.", 10, 100, 10, s.brightness);
    addInt("range", "Loot range", "How far loot is shown, in metres. Doors and usable things show within 12 m at most.", 5, 50, 5, s.range);
    addBool("usable", "Show doors and usable things", "Doors, cash machines and the like.", s.show[senses::kUsable]);
    addBool("cash", "Show cash", "Green.", s.show[senses::kCash]);
    addBool("drugs", "Show drugs", "Purple.", s.show[senses::kDrugs]);
    addBool("valuables", "Show valuables", "Jewellery, collectibles and the like.", s.show[senses::kValuables]);
    addBool("weapons", "Show weapons", "Weapons lying around, in red. Never the ones people hold.", s.show[senses::kWeapons]);
    addBool("carcasses", "Show animal carcasses", "Dead animals you can sell, in blue. Not the ones you carry or have in a vehicle.", s.show[senses::kCarcasses]);
    addBool("dots", "Loot on the minimap", "A blip on the minimap for each piece of loot in range.", s.dots);
    static constexpr const char* kBlipNames[] = {"By kind", "Green", "Pink", "Yellow", "Red", "Blue"};
    static_assert(sizeof kBlipNames / sizeof *kBlipNames == senses::kKinds);
    addInt("blip_size", "Blip size", "In percent.", 20, 200, 10, s.blipSize);
    addChoice("blip_colour", "Blip colour", "By kind: cash green, drugs pink, valuables yellow, weapons red, carcasses blue.", kBlipNames, s.blipColour);
    addInt("blip_most", "Most blips at once", "The nearest ones are shown.", 1, 40, 1, s.blipMost);
    addBool("markers", "Loot markers", "A small dot on screen over each piece of loot, also through walls.", s.markers);
    addBool("full_speed", "Focus at full speed", "No slow motion in Focus outside fights. Fights keep it.", s.fullSpeed);
    addBool("slow_driving", "Slow motion when driving", "Focus still slows time while you drive.", s.slowDriving);
    addBool("slow_aiming", "Slow motion when aiming", "Focus still slows time while you aim.", s.slowAiming);
    addBool("no_limit", "No Focus time limit", "Focus stays on until you end it, instead of 30 seconds. Fights, and driving in slow motion, keep the limit.", s.noLimit);
    addBool("hold", "Hold L3 + R3 for Focus", "Hold both sticks in and Focus ends when you let go. A quick press still switches it on or off.", s.hold);
    addBool("sprint", "Sprint in Focus", "You can run and sprint in Focus, and it stays on.", s.sprint);
    addBool("focus_music", "Music in Focus", "Headphones and radios play on in Focus at full speed.", s.focusMusic);
    addBool("slow_music", "Music in slow motion", "They also play on while Focus slows time. Off: they fade out for it.", s.slowMusic);
    addBool("no_tint", "No grey screen in Focus", "The picture keeps its colours. Focus's own glow stays, and so do your highlights.", s.noTint);

    pengvin_action_desc_t hold{};
    hold.size = sizeof hold;
    hold.id = PENGVIN_UTF8_LIT("hold_focus");
    hold.label = PENGVIN_UTF8_LIT("Hold for Focus");
    hold.description = PENGVIN_UTF8_LIT("Focus is on for as long as this is held. Not set by default.");
    hold.consume = true;
    hold.callback = onHold;
    g_hold = host->actions.register_action(host->actions.ctx, &hold);

    callbacks->tick = onTick;
    if (!canAskMouse()) callbacks->on_mouse = onMouse;
    if (build && !host->world.register_pre_upscale(host->world.ctx, onScene, 0)) log("Leonida Senses: no way into the scene: only the light sweep");
    log(build ? "Leonida Senses " MOD_VERSION " loaded (game build 1.0.2.1)"
              : "Leonida Senses " MOD_VERSION " loaded, but this isn't game build 1.0.2.1: it stays off");
    return true;
}
