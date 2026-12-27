// Well Fed for PengVIn: a native mod (ABI v1). Settings: Pause > PengVIn > Mods > Well Fed.
#include <cstddef>
#include <cstring>

#include "pengvin_mod.h"
#include "wellfed_core.h"

namespace {

// Title build 1.0.2.1: the one whose code the boost and hunger checks call.
constexpr uint32_t kTitleTimestamp = 0x6AF783D4u, kTitleImageSize = 0x0B06D000u;

const pengvin_host_api_t* g_host = nullptr;
double g_now = 0;

bool callNative(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc) {
    uint64_t scratch[2];
    return g_host->natives.invoke(id, args, argc, ret ? ret : scratch, ret ? retc : 0);
}

bool readTitle(uintptr_t addr, void* out, size_t len) {
    return g_host->memory.read(addr, static_cast<uint8_t*>(out), len);
}

bool writeTitle(uintptr_t addr, const void* data, size_t len) {
    return g_host->memory.write(addr, static_cast<const uint8_t*>(data), len);
}

bool callTitle(uintptr_t func, const uint64_t* args, size_t argc, uint64_t* rax) {
    uint32_t signal = 0;
    return g_host->memory.call_win64(func, args, argc, rax, &signal) && signal == 0;
}

pengvin_utf8_t utf8(const char* s) { return {reinterpret_cast<const uint8_t*>(s), std::strlen(s)}; }

void log(const char* text) { g_host->log(g_host->ctx, PENGVIN_LOG_INFO, utf8(text)); }

wellfed::WellFed* g_mod = nullptr;

void onBuffs(uintptr_t, pengvin_config_id_t, bool value) noexcept { g_mod->setBuffs(value); }
void onNoHunger(uintptr_t, pengvin_config_id_t, bool value) noexcept { g_mod->setNoHunger(value); }

void onKeepFocus(uintptr_t, pengvin_config_id_t, bool value) noexcept { g_mod->setKeepFocus(value); }

void onTick(uintptr_t, uint32_t, double dt, bool playerReady) noexcept {
    g_now += dt;
    g_mod->tick(g_now, playerReady);
}

}  // namespace

// Called by the exported pengvin_mod_entry (lib.rs).
extern "C" bool mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION ||
        host->size < offsetof(pengvin_host_api_t, memory) + sizeof(pengvin_memory_api_t) ||
        callbacks->size < sizeof(pengvin_mod_callbacks_t))
        return false;
    g_host = host;
    const bool build = host->title_timestamp == kTitleTimestamp && host->title_image_size == kTitleImageSize;
    static wellfed::WellFed mod({callNative, readTitle, writeTitle, callTitle, build ? host->title_base : 0, log});
    g_mod = &mod;

    const pengvin_config_api_t& cfg = host->config;
    const auto buffs = cfg.register_bool(
        cfg.ctx, PENGVIN_UTF8_LIT("buffs"), PENGVIN_UTF8_LIT("Food and drink buffs always on"),
        PENGVIN_UTF8_LIT("Health, stamina and Focus stay buffed, as after a meal, an energy drink and a coffee: "
                         "applied when a save loads, after a respawn or switch, and again whenever one runs out."),
        true, onBuffs, 0);
    const auto noHunger = cfg.register_bool(
        cfg.ctx, PENGVIN_UTF8_LIT("no_hunger"), PENGVIN_UTF8_LIT("No hunger"),
        PENGVIN_UTF8_LIT("Jason and Lucia never get hungry: their last meal is kept recent, so there is no Hungry notice "
                         "and no slower health regeneration."),
        true, onNoHunger, 0);
    const auto keepFocus = cfg.register_bool(
        cfg.ctx, PENGVIN_UTF8_LIT("keep_focus"), PENGVIN_UTF8_LIT("Focus drains only in combat"),
        PENGVIN_UTF8_LIT("Using Focus costs nothing until you are in a fight. It drains as usual while you are fighting "
                         "someone or someone is fighting you, and for 3 seconds after."),
        true, onKeepFocus, 0);
    mod.setBuffs(buffs ? cfg.get_bool(cfg.ctx, buffs) : true);
    mod.setNoHunger(noHunger ? cfg.get_bool(cfg.ctx, noHunger) : true);
    mod.setKeepFocus(keepFocus ? cfg.get_bool(cfg.ctx, keepFocus) : true);
    callbacks->tick = onTick;
    log(build ? "Well Fed " MOD_VERSION " loaded (game build 1.0.2.1)"
              : "Well Fed " MOD_VERSION " loaded (not game build 1.0.2.1: limited)");
    return true;
}
