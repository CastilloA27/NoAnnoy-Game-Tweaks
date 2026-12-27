// No Raid Cops for PengVIn: a native mod (ABI v1). Settings: Pause > PengVIn > Mods > No Raid Cops.
#include <cstddef>
#include <cstring>

#include "pengvin_mod.h"
#include "raid_core.h"

namespace {

constexpr uint32_t kTitleTimestamp = 0x6AF783D4u, kTitleImageSize = 0x0B06D000u;  // title build 1.0.2.1

const pengvin_host_api_t* g_host = nullptr;
double g_now = 0;

bool callNative(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc) {
    uint64_t scratch[2];
    return g_host->natives.invoke(id, args, argc, ret ? ret : scratch, ret ? retc : 0);
}

pengvin_utf8_t utf8(const char* s) { return {reinterpret_cast<const uint8_t*>(s), std::strlen(s)}; }

void log(const char* text) { g_host->log(g_host->ctx, PENGVIN_LOG_INFO, utf8(text)); }

void toast(const char* text) { g_host->toast(g_host->ctx, utf8(text), 4000); }

nrc::RaidGuard g_guard({callNative, log, toast});

void onEnabled(uintptr_t, pengvin_config_id_t, bool value) noexcept { g_guard.setEnabled(value); }
void onNotify(uintptr_t, pengvin_config_id_t, bool value) noexcept { g_guard.setNotify(value); }

void onTick(uintptr_t, uint32_t, double dt, bool playerReady) noexcept {
    g_now += dt;
    if (!playerReady) {
        if (g_guard.armed()) g_guard.release("player not ready");
        return;
    }
    g_guard.tick(g_now);
}

}  // namespace

// Called by the exported pengvin_mod_entry (lib.rs).
extern "C" bool mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    if (!host || !callbacks || host->abi_version != PENGVIN_MOD_ABI_VERSION || host->size < offsetof(pengvin_host_api_t, natives) + sizeof(pengvin_natives_api_t) ||
        callbacks->size < sizeof(pengvin_mod_callbacks_t))
        return false;
    g_host = host;
    const pengvin_config_api_t& cfg = host->config;
    const auto enabled = cfg.register_bool(
        cfg.ctx, PENGVIN_UTF8_LIT("enabled"), PENGVIN_UTF8_LIT("Hideout raids without police"),
        PENGVIN_UTF8_LIT("Inside a gang hideout (Illegal Operation) your wanted level stays at 0, so no police come. "
                         "Arriving with stars, or anywhere else, the police work as usual."),
        true, onEnabled, 0);
    const auto notify = cfg.register_bool(cfg.ctx, PENGVIN_UTF8_LIT("notify"), PENGVIN_UTF8_LIT("Notification"),
                                          PENGVIN_UTF8_LIT("A toast when a raid starts and the police are held off."),
                                          false, onNotify, 0);
    g_guard.setEnabled(enabled ? cfg.get_bool(cfg.ctx, enabled) : true);
    g_guard.setNotify(notify ? cfg.get_bool(cfg.ctx, notify) : false);
    const bool build = host->title_timestamp == kTitleTimestamp && host->title_image_size == kTitleImageSize;
    if (build) callbacks->tick = onTick;
    log(build ? "No Raid Cops " MOD_VERSION " loaded" : "No Raid Cops " MOD_VERSION ": not title build 1.0.2.1: off");
    return true;
}
