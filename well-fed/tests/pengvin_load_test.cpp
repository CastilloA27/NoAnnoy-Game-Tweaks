// Loads the built PengVIn mod with a fake host: entry, settings, ticks, natives and title-code access.
#include <dlfcn.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "pengvin_mod.h"

namespace {
int bools = 0, boosts = 0, reads = 0;
pengvin_config_bool_fn onChange[4];

pengvin_config_id_t regBool(uintptr_t, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t, bool def,
                            pengvin_config_bool_fn fn, uintptr_t) {
    assert(def && fn);
    std::printf("setting %.*s: %.*s\n", int(key.len), reinterpret_cast<const char*>(key.data), int(label.len),
                reinterpret_cast<const char*>(label.data));
    onChange[bools] = fn;
    return ++bools;
}
bool getBool(uintptr_t, pengvin_config_id_t) { return true; }
void logFn(uintptr_t, pengvin_log_level_t, pengvin_utf8_t m) {
    std::printf("log: %.*s\n", int(m.len), reinterpret_cast<const char*>(m.data));
}
bool invoke(uint64_t id, const uint64_t*, size_t n, uint64_t* r, size_t cap) {
    if (cap) r[0] = 0;
    if (id == 0x6471F11FF69D8A77ull && cap >= 2) r[0] = 5, r[1] = 0;
    if (id == 0x93551A734004CA67ull || id == 0xA062B76B21937A68ull) r[0] = 1;
    if (id == 0xB47AFE1F79A7F3ABull || id == 0x5C7300FDB87C96D6ull || id == 0x21568C7116B0B85Bull) {
        assert(n == 4);
        ++boosts;
    }
    return true;
}
bool memRead(uintptr_t, uint8_t* out, size_t len) {  // title code that isn't 1.0.2.1's
    ++reads;
    std::memset(out, 0xCC, len);
    return true;
}
bool callWin64(uintptr_t, const uint64_t*, size_t, uint64_t*, uint32_t*) {
    assert(!"no title calls on an unknown build");
    return false;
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
    host.title_base = 0x140000000ull;
    host.title_timestamp = 0x6AF783D4u;
    host.title_image_size = 0x0B06D000u;
    host.log = logFn;
    host.config.register_bool = regBool;
    host.config.get_bool = getBool;
    host.natives.invoke = invoke;
    host.memory.read = memRead;
    host.memory.write = [](uintptr_t, const uint8_t*, size_t) { assert(!"no writes on an unknown build"); return false; };
    host.memory.call_win64 = callWin64;
    pengvin_mod_callbacks_t cb{};
    cb.size = sizeof cb;
    assert(entry(&host, &cb) && cb.tick && bools == 3);
    for (int f = 0; f < 30 * 5; ++f) cb.tick(cb.user, f, 1.0 / 30, true);
    assert(boosts == 3 && reads >= 1);
    onChange[0](0, 1, false);
    onChange[1](0, 2, false);
    onChange[2](0, 3, false);
    std::printf("pengvin_load_test: ok (%d boosts)\n", boosts);
    return 0;
}
