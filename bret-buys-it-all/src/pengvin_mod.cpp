// Bret Buys It All for PengVIn: a native mod (ABI v1.6). Settings: Pause > PengVIn > Mods > Bret Buys It All.
// It answers a few questions the game's scripts ask, and ends the photo script's wait for a pickup. No game code or save is changed.
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "pengvin_mod.h"

namespace {

constexpr uint32_t kTitleTimestamp = 0x6AF783D4u, kTitleImageSize = 0x0B06D000u;  // title build 1.0.2.1

// Title build 1.0.2.1 native ids (ragetools/vi-natives; argument cells in brackets, a Ped is two).
constexpr uint64_t TRY_GET_COOLDOWN_EXPIRY_TIME = 0xF26BBB12D65832CFull;  // [2] cooldown, time* -> BOOL
constexpr uint64_t GET_CLOCK_DAY_OF_MONTH = 0x3ABB7F5A20D02869ull;        // [0] -> int
constexpr uint64_t GET_HASH_OF_THIS_SCRIPT_NAME = 0xA3D9B69F43D36D80ull;  // [0] -> Hash
constexpr uint64_t GET_PED_QUALITY = 0x0A6AED2813CDC146ull;               // [2] ped -> its quality record
constexpr uint64_t QUERY_DATA_ITEM_HAS_TAG = 0xD4CB61185D342A33ull;       // [2] tag, record -> BOOL
constexpr uint64_t IS_ENTITY_ATTACHED = 0x40A63F48119529C5ull;            // [2] entity -> BOOL
constexpr uint64_t IS_ENTITY_ATTACHED_TO_ANY_VEHICLE = 0xD18C98B6ED2091F2ull;  // [2] entity -> BOOL
constexpr uint64_t GET_PED_CONFIG_FLAG = 0x376D4AEC811ACEE7ull;           // [3] ped, flag -> BOOL
constexpr uint64_t STOP_SCRIPT_TIMER = 0x6E17E8E6D54EB2D2ull;             // [1] timer*
constexpr uint64_t DOES_BLIP_EXIST = 0xBF7F4C4E327D05E8ull;               // [1] blip -> BOOL
constexpr uint64_t REMOVE_BLIP = 0xB8555AB50D3C3625ull;                   // [1] blip*
constexpr uint64_t IS_INTERACTION_DISABLED = 0x8BA5CC8DCA89ED52ull;       // [1] prompt -> BOOL, false while it is on screen
constexpr uint64_t DISABLE_CONTROL_ACTION = 0xF863094301664992ull;        // [3] 0, action, true: for this frame
constexpr uint64_t STAT_HUNTER_PED_SOLD = 0x0D26F145E9363803ull;          // [6] seller, animal, price, 0

constexpr uint32_t kPhotoWait = 0x92D905B6u;     // the cooldown the photo script starts after a sale
constexpr uint32_t kShopScript = 0xE4553628u;    // Bret's counter
constexpr uint32_t kPhotoAnimals = 0x9AF9189Bu;  // the tag of animals he takes by photo; only the photo scripts ask for it
constexpr uint32_t kHuntable = 0xFD7CB6DFu;      // the tag of animals he buys at all

constexpr uint32_t kPhoneButton = 0x4CF871D0u;    // INPUT_PHONE, the same d-pad button as the photo prompt
constexpr uint32_t kSentFlag = 766;               // of a ped: he has its photo already

// The photo script's object, and what it keeps of each animal it offers a photo of.
constexpr uintptr_t kAnimals = 616, kState = 636, kInPhoto = 680, kTimer = 696;
constexpr uint32_t kRefresh = 1u << 0;    // of kState: a wait is over, so every offer is made again
constexpr uint32_t kAwaited = 1u << 22;   // a photo is sent and its animal not picked up yet: no other photo
constexpr uintptr_t kEntries = 16, kUsed = 24;  // of the dictionary
constexpr uintptr_t kFirst = 40, kEntry = 32;   // of its entries: hash, next, ped, record
constexpr uintptr_t kPrompt = 12, kBlip = 16, kFlags = 20;  // of a record
constexpr uint32_t kSent = 2;             // of a record's flags
constexpr int kMost = 5;                  // the script forgets one when there are more, even one that isn't paid yet

const pengvin_host_api_t* g_host = nullptr;
enum : uint32_t { kIconsAll, kIconsNotLoaded, kIconsNone, kIconChoices };
bool g_on = true, g_noWait = true, g_fullPrice = true, g_small = true, g_keepUnpaid = true, g_noPhone = true;
uint32_t g_icons = kIconsNotLoaded;
bool g_changed = false;         // a setting: the script's offers and icons are made again
uint64_t g_animal[2] = {0, 0};  // the last one whose quality was asked for
uint32_t g_days = 0;
uintptr_t g_photos = 0;         // the photo script's object, once seen
double g_wait = 0, g_silent = 0;  // g_silent: since the photo script last asked about its wait, which it does all the time

uint64_t native(uint64_t id, const uint64_t* args = nullptr, size_t argc = 0) {
    uint64_t r[2] = {0, 0};
    return g_host->natives.invoke(id, args, argc, r, 2) ? r[0] : 0;
}

pengvin_utf8_t utf8(const char* s) { return {reinterpret_cast<const uint8_t*>(s), std::strlen(s)}; }
void log(const char* text) { g_host->log(g_host->ctx, PENGVIN_LOG_INFO, utf8(text)); }

struct Animal { uint64_t ped[2]; uintptr_t record; uint32_t prompt, blip, flags; };

template <class T> bool read(uintptr_t at, T& out) { return at > 0x10000 && g_host->memory.read(at, reinterpret_cast<uint8_t*>(&out), sizeof out); }
bool inScript(uint32_t script) { return uint32_t(native(GET_HASH_OF_THIS_SCRIPT_NAME)) == script; }

// The animals of the photo script's object at AT; -1 if that isn't one.
int animals(uintptr_t at, Animal (&out)[16]) {
    uint64_t dictionary = 0, entries = 0;
    int32_t used = 0, room = 0, size = 0;
    uint32_t state = 0;
    if (!at || at % 8 || !read(at + kState, state) || state >> 25 || !read(at + kAnimals, dictionary) || dictionary % 8 || !read(dictionary + kEntries, entries) ||
        !read(dictionary + kUsed, used) || used < 0 || used > 16 || entries % 8 || !read(entries + 8, room) || room < used || room > 64 ||
        !read(entries + 16, size) || size != int32_t(kEntry))
        return -1;
    int n = 0;
    for (int i = 0; i < used; ++i) {
        struct { int32_t hash, next; uint64_t ped[2], record; } e;
        if (!read(entries + kFirst + size_t(i) * kEntry, e)) return -1;
        if (e.hash < 0) continue;  // a free one
        Animal& a = out[n];
        a = {{e.ped[0], e.ped[1]}, uintptr_t(e.record), 0, 0, 0};
        if (!read(a.record + kPrompt, a.prompt) || !read(a.record + kBlip, a.blip) || !read(a.record + kFlags, a.flags)) return -1;
        ++n;
    }
    return n;
}

bool loaded(const uint64_t* ped) { return uint8_t(native(IS_ENTITY_ATTACHED_TO_ANY_VEHICLE, ped, 2)); }

bool change(uint32_t clear, uint32_t set) {
    uint32_t state = 0;
    if (!read(g_photos + kState, state)) return false;
    state = (state & ~clear) | set;
    return g_host->memory.write(g_photos + kState, reinterpret_cast<const uint8_t*>(&state), sizeof state);
}

// The counter counts each day's animals and halves the price after the third. It asks for the day only for that count,
// so a day that is always another one keeps it at the first.
bool beforeDay(uintptr_t, uint64_t, const uint64_t*, uint32_t, uint64_t* r) noexcept {
    if (!g_on || !g_fullPrice || !inScript(kShopScript)) return false;
    r[0] = 1000 + g_days++ % 5000;
    return true;
}

bool beforeQuality(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t*) noexcept {
    g_animal[0] = n > 0 ? a[0] : 0, g_animal[1] = n > 1 ? a[1] : 0;
    return false;
}

// "Is this one for a photo?" becomes "does he buy it?", except for an animal that is carried or loaded up.
bool beforeTag(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t* r) noexcept {
    if (!g_on || !g_small || n < 2 || uint32_t(a[0]) != kPhotoAnimals || uint8_t(native(IS_ENTITY_ATTACHED, g_animal, 2))) return false;
    const uint64_t ask[2] = {kHuntable, a[1]};
    if (!uint8_t(native(QUERY_DATA_ITEM_HAS_TAG, ask, 2))) return false;
    r[0] = 1;
    return true;
}

// Once he has answered (the timer for it is over), the script would wait until the animal is picked up, which is when the
// player is far away. Every sent photo is paid when its own animal is picked up, so the next one needn't wait for that.
void takeNext() {
    uint64_t taking[2] = {1, 1};
    uint32_t state = 0;
    int32_t timer = 1;
    if (g_on && g_noWait && read(g_photos + kInPhoto, taking) && !taking[0] && !taking[1] && read(g_photos + kTimer, timer) && !timer &&
        read(g_photos + kState, state) && state & kAwaited && change(kAwaited, kRefresh))
        log("Bret Buys It All: he has answered: ready for the next photo");
}

// Finds the photo script's object: it stops the timer kept in it. Any script may stop one, so an animal must be listed there.
bool beforeTimerStops(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t*) noexcept {
    if (g_photos || n < 1 || a[0] < 0x10000) return false;
    Animal list[16];
    if (animals(uintptr_t(a[0]) - kTimer, list) < 1) return false;
    g_photos = uintptr_t(a[0]) - kTimer;
    log("Bret Buys It All: found his list of animals");
    return false;
}

// "Has he got its photo?" is asked before an animal is offered. Yes for one in a vehicle, and for a sixth one while a sent one
// isn't paid: that would be forgotten.
bool beforeFlag(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t* r) noexcept {
    if (!g_on || n < 3 || uint32_t(a[2]) != kSentFlag) return false;
    bool no = g_small && g_icons != kIconsAll && loaded(a);
    Animal list[16];
    const int count = no || !g_keepUnpaid || !g_photos ? 0 : animals(g_photos, list);
    if (count >= kMost) {
        bool known = false, unpaid = false;
        for (int i = 0; i < count; ++i) known = known || (list[i].ped[0] == a[0] && list[i].ped[1] == a[1]), unpaid = unpaid || list[i].flags & kSent;
        no = unpaid && !known;
    }
    if (no) r[0] = 1;
    return no;
}

// The photo prompt and the phone share a button. The phone gets it while a message is on screen, such as his answer, and while
// the prompt is greyed out. So the phone doesn't get it while a prompt for an unsent animal is up.
void keepPhoneShut() {
    static bool was = false;
    bool up = false;
    Animal list[16];
    const int count = g_on && g_noPhone ? animals(g_photos, list) : 0;
    for (int i = 0; i < count && !up; ++i) {
        const uint64_t prompt = list[i].prompt;
        up = prompt && !(list[i].flags & kSent) && !uint8_t(native(IS_INTERACTION_DISABLED, &prompt, 1));
    }
    if (up) {
        const uint64_t button[3] = {0, kPhoneButton, 1};
        native(DISABLE_CONTROL_ACTION, button, 3);
    }
    if (up && !was) log("Bret Buys It All: photo prompt up: the phone stays shut");
    was = up;
}

// An animal keeps its camera icon when it is put into a vehicle: the game's own photo animals never fit in one.
void sortIcons() {
    static uint64_t in[16][2];  // the ones in a vehicle at the last look
    static int inCount = 0;
    Animal list[16];
    const int count = animals(g_photos, list);
    if (count < 0) { g_photos = 0, inCount = 0; return; }
    if (g_changed && change(0, kRefresh)) g_changed = false;
    const uint32_t icons = g_on ? g_icons : uint32_t(kIconsAll);
    if (icons == kIconsAll) { inCount = 0; return; }
    bool out = false, inside[16];
    for (int i = 0; i < count; ++i) {
        const Animal& a = list[i];
        bool was = false;
        for (int k = 0; k < inCount; ++k) was = was || (in[k][0] == a.ped[0] && in[k][1] == a.ped[1]);
        inside[i] = loaded(a.ped);
        if (!inside[i]) out = out || was;
        const uint64_t blip = a.blip;
        if ((!inside[i] && icons != kIconsNone) || !blip || !uint8_t(native(DOES_BLIP_EXIST, &blip, 1))) continue;
        alignas(16) uint32_t copy[4] = {a.blip, 0, 0, 0};
        const uint64_t at = reinterpret_cast<uintptr_t>(copy);
        native(REMOVE_BLIP, &at, 1);
        static bool told = false;
        if (!told) told = true, log("Bret Buys It All: took a camera icon off");
    }
    inCount = 0;
    for (int i = 0; i < count; ++i)
        if (inside[i]) in[inCount][0] = list[i].ped[0], in[inCount][1] = list[i].ped[1], ++inCount;
    if (out) change(0, kRefresh);  // taken out again: its icon comes back
}

// While the photo script runs, as icons and prompts are only known to the script that made them.
void inPhotoScript() {
    keepPhoneShut();
    if (g_wait < .25) return;
    g_wait = 0;
    takeNext();
    sortIcons();
}

// No wait is running, so the script ends the one it is in and takes the next photo.
bool beforeWait(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t* r) noexcept {
    if (n < 2 || uint32_t(a[0]) != kPhotoWait) return false;
    g_silent = 0;
    static unsigned asked = 0;
    if (!g_photos && a[1] > 0x10000 && ++asked % 16 == 1) {  // it asks with a local variable; its object is among the values around that
        Animal list[16];
        for (int i = 0; i < 128 && !g_photos; ++i) {
            const uintptr_t at = uintptr_t(a[1]) + 8 * uintptr_t(i / 2) * (i % 2 ? 1 : uintptr_t(-1));
            uint64_t object = 0;
            if (!read(at, object)) continue;
            for (uint64_t from = object; from <= object + 8 && !g_photos; from += 8)
                if (object < 1ull << 47 && animals(from, list) > 0) g_photos = from;
        }
        if (g_photos) log("Bret Buys It All: found his list of animals");
    }
    if (g_photos) inPhotoScript();
    if (!g_on || !g_noWait) return false;
    r[0] = 0;
    return true;
}

void onTick(uintptr_t, uint32_t, double dt, bool ready) noexcept {
    g_wait += dt;
    if (!ready || (g_silent += dt) > 2) g_photos = 0;  // the script has ended
}

bool beforeSold(uintptr_t, uint64_t, const uint64_t* a, uint32_t n, uint64_t*) noexcept {
    if (n < 5) return false;
    char text[80];
    std::snprintf(text, sizeof text, "Bret Buys It All: sold by photo for $%lld", static_cast<long long>(a[4]));
    log(text);
    return false;
}

void onBool(uintptr_t user, pengvin_config_id_t, bool value) noexcept {
    bool* setting = reinterpret_cast<bool*>(user);
    *setting = value;
    if (setting == &g_on || setting == &g_small) g_changed = true;
}
void onIcons(uintptr_t, pengvin_config_id_t, uint32_t value) noexcept { if (value < kIconChoices) g_icons = value, g_changed = true; }

void addBool(const char* key, const char* label, const char* text, bool& value) {
    const auto& c = g_host->config;
    const auto id = c.register_bool(c.ctx, utf8(key), utf8(label), utf8(text), value, onBool, reinterpret_cast<uintptr_t>(&value));
    if (id) value = c.get_bool(c.ctx, id);
}

}  // namespace

// Called by the exported pengvin_mod_entry (lib.rs).
extern "C" bool mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION ||
        host->size < offsetof(pengvin_host_api_t, native_watch) + sizeof(pengvin_native_watch_api_t) || !host->native_watch.watch)
        return false;
    g_host = host;
    addBool("enabled", "Bret Buys It All", "Off: everything about Bret is as in the game, whatever is set below.", g_on);
    addBool("no_wait", "No wait between photos", "Bret takes the next photo as soon as he has answered the last one. Each animal is paid when he picks it up, once you are far enough away.", g_noWait);
    addBool("full_price", "Full price at his counter", "Every animal you bring in pays in full. Normally only the first three each day do; the rest pay half.", g_fullPrice);
    addBool("small", "Small animals by photo", "Bret also picks up small animals you photograph, not just the big ones. Carried ones and ones in a vehicle don't count.", g_small);
    addBool("keep_unpaid", "Never lose an unpaid animal", "The game keeps track of five animals and forgets one for a sixth, even one Bret hasn't paid for. On: a sixth isn't offered until he has paid.", g_keepUnpaid);
    addBool("no_phone", "Photo button never opens the phone", "The photo prompt and the phone share a button. On: while the prompt is on screen, the button doesn't open the phone or a message.", g_noPhone);
    const pengvin_utf8_t icons[kIconChoices] = {utf8("All"), utf8("Not in vehicles"), utf8("None")};
    const auto& c = host->config;
    const auto id = c.register_choice(c.ctx, utf8("icons"), utf8("Camera icons"), utf8("The icons over animals you can photograph for Bret. You can take the photo without them too."), icons, kIconChoices, g_icons, onIcons, 0);
    if (id) onIcons(0, id, c.get_choice(c.ctx, id));
    if (host->title_timestamp != kTitleTimestamp || host->title_image_size != kTitleImageSize) {
        log("Bret Buys It All " MOD_VERSION ": this isn't game build 1.0.2.1: it stays off");
        return true;
    }
    const auto& w = host->native_watch;
    const struct { uint64_t id; pengvin_native_pre_fn pre; const char* what; } kWatches[] = {
        {TRY_GET_COOLDOWN_EXPIRY_TIME, beforeWait, "the wait between photos"},
        {GET_CLOCK_DAY_OF_MONTH, beforeDay, "the price at the counter"},
        {GET_PED_QUALITY, beforeQuality, "the animal in a photo"},
        {QUERY_DATA_ITEM_HAS_TAG, beforeTag, "small animals"},
        {STOP_SCRIPT_TIMER, beforeTimerStops, "his answers"},
        {GET_PED_CONFIG_FLAG, beforeFlag, "animals in vehicles"},
        {STAT_HUNTER_PED_SOLD, beforeSold, "sales, for this log"},
    };
    for (const auto& k : kWatches) {
        const pengvin_native_watch_desc_t desc{sizeof desc, k.id, k.pre, nullptr, 0};
        if (w.watch(w.ctx, &desc)) continue;
        char text[120];
        std::snprintf(text, sizeof text, "Bret Buys It All: can't watch %s: that part stays as in the game", k.what);
        log(text);
    }
    callbacks->tick = onTick;
    log("Bret Buys It All " MOD_VERSION " loaded (game build 1.0.2.1)");
    return true;
}
