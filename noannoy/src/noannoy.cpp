// NoAnnoy for PengVIn: the four parts as one mod (ABI v1). Settings: Pause > PengVIn > Mods > NoAnnoy.
// Each part is the mod in its own folder; here they get one settings page, with their keys and labels kept apart.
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

struct Part { bool (*entry)(const pengvin_host_api_t*, pengvin_mod_callbacks_t*); const char *key, *label; };
constexpr Part kParts[] = {{senses_entry, "", ""}, {radio_entry, "radio_", "Radio: "}, {food_entry, "food_", "Food: "}, {raids_entry, "raids_", "Raids: "}};
constexpr size_t kCount = sizeof kParts / sizeof *kParts;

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
    const bool focus = label.len > 5 && !std::memcmp(label.data, "Focus", 5);  // Well Fed's Focus switch speaks for itself
    const Joined k(g_part->key, key), l(focus ? "" : g_part->label, label);
    return g_real->config.register_bool(ctx, k.text, l.text, text, def, fn, user);
}
pengvin_config_id_t regInt(uintptr_t ctx, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, int64_t def, int64_t lo, int64_t hi, int64_t step, pengvin_config_int_fn fn, uintptr_t user) {
    const Joined k(g_part->key, key), l(g_part->label, label);
    return g_real->config.register_int(ctx, k.text, l.text, text, def, lo, hi, step, fn, user);
}
pengvin_config_id_t regChoice(uintptr_t ctx, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, const pengvin_utf8_t* options, size_t n, uint32_t def, pengvin_config_choice_fn fn, uintptr_t user) {
    const Joined k(g_part->key, key), l(g_part->label, label);
    return g_real->config.register_choice(ctx, k.text, l.text, text, options, n, def, fn, user);
}

void onTick(uintptr_t, uint32_t frame, double dt, bool ready) noexcept {
    for (const auto& p : g_parts)
        if (p.tick) p.tick(p.user, frame, dt, ready);
}
void onOverlay(uintptr_t, const pengvin_overlay_t* surface) noexcept {
    for (const auto& p : g_parts)
        if (p.overlay) p.overlay(p.user, surface);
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
    callbacks->overlay = onOverlay;
    return true;
}
