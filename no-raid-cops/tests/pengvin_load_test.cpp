// Loads the built PengVIn mod with a fake host: entry, settings, ticks and the natives it calls.
#include <dlfcn.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "pengvin_mod.h"

namespace {
int bools = 0, toasts = 0, calls = 0, wanted = 0, logs = 0;
bool inCompound = false, ignore = false;
pengvin_config_bool_fn onChange[2];

pengvin_config_id_t regBool(uintptr_t, pengvin_utf8_t key, pengvin_utf8_t, pengvin_utf8_t, bool def,
                            pengvin_config_bool_fn fn, uintptr_t) {
    onChange[bools] = fn;
    assert(def == (std::strncmp(reinterpret_cast<const char*>(key.data), "enabled", key.len) == 0));  // toasts are opt-in
    std::printf("setting %.*s\n", int(key.len), reinterpret_cast<const char*>(key.data));
    return ++bools;
}
bool getBool(uintptr_t, pengvin_config_id_t id) { return id == 1; }  // the defaults
void logFn(uintptr_t, pengvin_log_level_t, pengvin_utf8_t m) {
    ++logs;
    std::printf("log: %.*s\n", int(m.len), reinterpret_cast<const char*>(m.data));
}
void toastFn(uintptr_t, pengvin_utf8_t m, uint32_t) { ++toasts; std::printf("toast: %.*s\n", int(m.len), reinterpret_cast<const char*>(m.data)); }
bool invoke(uint64_t id, const uint64_t* a, size_t n, uint64_t* r, size_t cap) {
    ++calls;
    if (cap) r[0] = 0;
    if (id == 0x6471F11FF69D8A77ull && cap >= 2) r[0] = 5, r[1] = 0;
    if (id == 0x93551A734004CA67ull) r[0] = 1;
    if (id == 0x1D4867B52FB3052Eull) r[0] = 5;
    if (id == 0x9F09554B2B2A8CCDull) r[0] = inCompound;
    if (id == 0xF6740262543ACD06ull) r[0] = uint32_t(wanted);
    if (id == 0x6D738559B1B46693ull) wanted = 0;
    if (id == 0xC6E004E4798B2EC7ull) { assert(n == 3); ignore = a[2]; }
    return true;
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
    host.toast = toastFn;
    host.config.register_bool = regBool;
    host.config.get_bool = getBool;
    host.natives.invoke = invoke;
    pengvin_mod_callbacks_t cb{};
    cb.size = sizeof cb;
    assert(entry(&host, &cb) && !cb.tick && bools == 2);  // another title build: off
    bools = 0;
    host.title_timestamp = 0x6AF783D4u;
    host.title_image_size = 0x0B06D000u;
    assert(entry(&host, &cb) && cb.tick && bools == 2);
    for (int f = 0; f < 30; ++f) cb.tick(cb.user, f, 1.0 / 30, true);
    assert(!ignore);
    inCompound = true;  // the iterator answers nothing here: the area check alone decides
    for (int f = 0; f < 30; ++f) cb.tick(cb.user, f, 1.0 / 30, true);
    assert(ignore && toasts == 0);
    wanted = 3;
    cb.tick(cb.user, 0, 1.0 / 30, true);
    assert(wanted == 0);
    inCompound = false;
    for (int f = 0; f < 30 * 12; ++f) cb.tick(cb.user, f, 1.0 / 30, true);
    assert(!ignore);
    onChange[1](0, 2, true);
    inCompound = true;
    for (int f = 0; f < 30; ++f) cb.tick(cb.user, f, 1.0 / 30, true);
    assert(ignore && toasts == 1);
    std::printf("pengvin_load_test: ok (%d native calls)\n", calls);
    return 0;
}
