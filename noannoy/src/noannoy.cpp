// NoAnnoy for PengVIn: the four parts as one mod (ABI v1). Settings: Pause > PengVIn > Mods > NoAnnoy.
// Each part is the mod in its own folder; here they get one settings page, with their keys kept apart.
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "pengvin_mod.h"

extern "C" {
bool senses_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks);
bool radio_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks);
bool food_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks);
bool raids_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks);
}

namespace {

struct Part { bool (*entry)(const pengvin_host_api_t*, pengvin_mod_callbacks_t*); const char* key; };
constexpr Part kParts[] = {{senses_entry, ""}, {food_entry, "food_"}, {radio_entry, "radio_"}, {raids_entry, "raids_"}};
constexpr size_t kCount = sizeof kParts / sizeof *kParts;

// PengVIn gives a mod one flat page, in the order things are registered: each label starts with its group.
constexpr const char* kLabels[][2] = {
    {"outlines", "Highlights: On"}, {"style", "Highlights: Style"}, {"line_colour", "Highlights: Outline colour"},
    {"thickness", "Highlights: Outline thickness"}, {"sweep_colour", "Highlights: Sweep colour"}, {"brightness", "Highlights: Sweep brightness"},
    {"range", "Highlights: Range"}, {"usable", "Highlights: Doors and usable things"}, {"cash", "Highlights: Cash"}, {"drugs", "Highlights: Drugs"},
    {"valuables", "Highlights: Valuables"}, {"weapons", "Highlights: Weapons"}, {"markers", "Highlights: Dots on loot"}, {"dots", "Highlights: Loot on the minimap"},
    {"full_speed", "Focus: Full speed"}, {"slow_driving", "Focus: Slow motion when driving"}, {"no_limit", "Focus: No time limit"},
    {"hold", "Focus: Hold L3 + R3"}, {"food_keep_focus", "Focus: Drains only in combat"},
    {"food_buffs", "Food: Buffs always on"}, {"food_no_hunger", "Food: No hunger"},
    {"radio_to_car", "Radio: Headphones to car"}, {"radio_to_earbuds", "Radio: Car to headphones"}, {"radio_stay_on", "Radio: Headphones stay on in cars"},
    {"radio_keep_earbuds", "Radio: Headphones instead of the car's radio"},
    {"raids_enabled", "Raids: No police in hideouts"}, {"raids_notify", "Raids: Notification"},
};
pengvin_utf8_t labelFor(pengvin_utf8_t key, pengvin_utf8_t own) {
    for (const auto& l : kLabels)
        if (std::strlen(l[0]) == key.len && !std::memcmp(l[0], key.data, key.len)) return {reinterpret_cast<const uint8_t*>(l[1]), std::strlen(l[1])};
    return own;
}

const pengvin_host_api_t* g_real = nullptr;
pengvin_host_api_t g_host;  // the real one, but for registering settings
const Part* g_part = nullptr;  // whose entry is running
pengvin_mod_callbacks_t g_parts[kCount];

// PREFIX + TEXT, for the length of a call. PengVIn copies what it is given.
struct Joined {
    char buf[96];
    pengvin_utf8_t text;
    Joined(const char* prefix, pengvin_utf8_t t) {
        const int n = std::snprintf(buf, sizeof buf, "%s%.*s", prefix, int(t.len), reinterpret_cast<const char*>(t.data));
        text = {reinterpret_cast<const uint8_t*>(buf), size_t(n) < sizeof buf ? size_t(n) : sizeof buf - 1};
    }
};

pengvin_config_id_t regBool(uintptr_t ctx, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, bool def, pengvin_config_bool_fn fn, uintptr_t user) {
    const Joined k(g_part->key, key);
    return g_real->config.register_bool(ctx, k.text, labelFor(k.text, label), text, def, fn, user);
}
pengvin_config_id_t regInt(uintptr_t ctx, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, int64_t def, int64_t lo, int64_t hi, int64_t step, pengvin_config_int_fn fn, uintptr_t user) {
    const Joined k(g_part->key, key);
    return g_real->config.register_int(ctx, k.text, labelFor(k.text, label), text, def, lo, hi, step, fn, user);
}
pengvin_config_id_t regChoice(uintptr_t ctx, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, const pengvin_utf8_t* options, size_t n, uint32_t def, pengvin_config_choice_fn fn, uintptr_t user) {
    const Joined k(g_part->key, key);
    return g_real->config.register_choice(ctx, k.text, labelFor(k.text, label), text, options, n, def, fn, user);
}

void onTick(uintptr_t, uint32_t frame, double dt, bool ready) noexcept {
    for (const auto& p : g_parts)
        if (p.tick) p.tick(p.user, frame, dt, ready);
}

}  // namespace

// Called by the exported pengvin_mod_entry (lib.rs).
extern "C" bool mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION || host->size < sizeof g_host ||
        callbacks->size < sizeof(pengvin_mod_callbacks_t))
        return false;
    g_real = host;
    std::memcpy(&g_host, host, sizeof g_host);
    g_host.size = sizeof g_host;
    g_host.config.register_bool = regBool;
    g_host.config.register_int = regInt;
    g_host.config.register_choice = regChoice;
    for (size_t i = 0; i < kCount; ++i) {
        g_part = &kParts[i];
        g_parts[i] = {};
        g_parts[i].size = sizeof g_parts[i];
        if (!g_part->entry(&g_host, &g_parts[i])) return false;
    }
    callbacks->tick = onTick;
    return true;
}
