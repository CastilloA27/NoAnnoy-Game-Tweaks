// Loads the built PengVIn mod with a fake host: entry, settings, ticks and overlay, on a title whose code doesn't match.
#include <dlfcn.h>

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>

#include "pengvin_mod.h"

namespace {
int bools = 0, ints = 0, choices = 0, actions = 0, reads = 0;
pengvin_pre_upscale_hook_fn scene = nullptr;
void logFn(uintptr_t, pengvin_log_level_t, pengvin_utf8_t m) { std::printf("log: %.*s\n", int(m.len), reinterpret_cast<const char*>(m.data)); }
}  // namespace

int mouseAsked = 0;

int main(int argc, char** argv) {
    assert(argc == 2);
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    assert(lib);
    auto entry = reinterpret_cast<pengvin_mod_entry_fn>(dlsym(lib, "pengvin_mod_entry"));
    assert(entry);
    static pengvin_host_api_t host{};
    pengvin_mod_callbacks_t cb{};
    cb.size = sizeof cb;
    host.abi_version = PENGVIN_MOD_ABI_VERSION;
    host.size = offsetof(pengvin_host_api_t, memory_ext);
    assert(!entry(&host, &cb));  // too old a host
    host.size = sizeof host;
    host.title_base = 0x140000000ull;
    host.title_timestamp = 0x6AF783D4u;
    host.title_image_size = 0x0B06D000u;
    host.log = logFn;
    host.config.register_bool = [](uintptr_t, pengvin_utf8_t key, pengvin_utf8_t label, pengvin_utf8_t text, bool def, pengvin_config_bool_fn fn, uintptr_t user) -> pengvin_config_id_t {
        assert(fn && user && text.len && (def || key.len == 7 || key.len == 4));  // only "markers" is off
        std::printf("setting %.*s: %.*s\n", int(key.len), reinterpret_cast<const char*>(key.data), int(label.len), reinterpret_cast<const char*>(label.data));
        fn(user, 1, true);
        return pengvin_config_id_t(++bools);
    };
    host.config.register_int = [](uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t, int64_t def, int64_t lo, int64_t hi, int64_t, pengvin_config_int_fn fn, uintptr_t user) -> pengvin_config_id_t {
        assert(def >= lo && def <= hi && fn && user);
        return pengvin_config_id_t(100 + ++ints);
    };
    host.config.register_choice = [](uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t, const pengvin_utf8_t* o, size_t n, uint32_t def, pengvin_config_choice_fn fn, uintptr_t user) -> pengvin_config_id_t {
        assert(o && n >= 5 && def < n && fn && user);
        for (uint32_t i = 0; i < n; ++i) fn(user, 1, i);
        return pengvin_config_id_t(200 + ++choices);
    };
    host.config.get_choice = [](uintptr_t, pengvin_config_id_t) { return uint32_t(1); };
    host.config.get_bool = [](uintptr_t, pengvin_config_id_t) { return true; };
    host.config.get_int = [](uintptr_t, pengvin_config_id_t) { return int64_t(20); };
    host.actions.register_action = [](uintptr_t, const pengvin_action_desc_t* d) -> pengvin_action_id_t {
        assert(d->size == sizeof *d && d->callback && !d->default_key.vk && !d->default_pad.buttons);
        return pengvin_action_id_t(++actions);
    };
    host.actions_ext.is_down = [](uintptr_t, pengvin_action_id_t) { return false; };
    host.input.pad_state = [](uint32_t slot, pengvin_pad_t* p) { p->buttons = PENGVIN_PAD_ALL_BUTTONS; return slot == 0; };
    host.hooks.stage_entry = [](uintptr_t, uintptr_t a, const uint8_t* e, size_t n, pengvin_hook_callback_fn before, pengvin_hook_callback_fn after, uintptr_t, const uint64_t* g) {
        if (a == 0x1427FD3E0) {  // the walking speed: asked of an ability without a ped
            const uint8_t head[11] = {0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x81, 0x08, 0x01, 0x00, 0x00};
            assert(n == 11 && !std::memcmp(e, head, 11) && before && !after && g && !*g);
            pengvin_regs_t c{};
            before(0, &c);
            assert(c.rcx && !*reinterpret_cast<const uint64_t*>(c.rcx + 0x108));
            return true;
        }
        assert(a == 0x1427FB790 && n == 7 && e[0] == 0x56 && e[3] == 0x48 && e[6] == 0x20 && before && !after && g && !*g);
        pengvin_regs_t c{};
        c.rcx = 5, c.ret = 0x14282FFAC;  // the player's own press ends Focus; anything else is asked to end nothing
        before(0, &c); assert(c.rcx == 5);
        c.ret = 0x142D9F34C; before(0, &c); assert(c.rcx == 5);  // aiming takes over
        c.ret = 0x142804C1E; before(0, &c); assert(c.rcx != 5 && c.rcx);
        pengvin_regs_t r{};
        r.ret = 0x142804C1E;
        r.rcx = 1, before(0, &r);
        assert(!(reinterpret_cast<const uint8_t*>(r.rcx)[0xA9] & 2));  // an ability that isn't on
        return true;
    };
    host.hooks.stage_call = [](uintptr_t, uintptr_t site, uintptr_t target, pengvin_hook_callback_fn before, pengvin_hook_callback_fn after, uintptr_t, const uint64_t* g, bool skip) {
        assert(site == 0x14035B6ED && target == 0x14035B7D0 && before && !after && g && !*g && !skip);
        pengvin_regs_t c{};
        before(0, &c); assert(c.rcx == 0);  // not in Focus at full speed: as the title has it
        return true;
    };
    host.input_more.mouse_buttons = [](uintptr_t) { ++mouseAsked; return uint32_t(PENGVIN_MOUSE_RIGHT); };
    host.input.is_key_down = [](uint8_t) { return false; };
    host.world.register_pre_upscale = [](uintptr_t, pengvin_pre_upscale_hook_fn fn, uintptr_t) { scene = fn; return uint64_t(1); };
    host.natives.invoke = [](uint64_t, const uint64_t*, size_t, uint64_t*, size_t) { assert(!"no natives on unknown code"); return false; };
    host.memory.read = [](uintptr_t, uint8_t* out, size_t n) { ++reads; std::memset(out, 0xCC, n); return true; };
    host.memory.write = [](uintptr_t, const uint8_t*, size_t) { assert(!"no writes on unknown code"); return false; };
    host.memory.call_win64 = [](uintptr_t, const uint64_t*, size_t, uint64_t*, uint32_t*) { assert(!"no title calls on unknown code"); return false; };
    assert(entry(&host, &cb) && cb.tick && !cb.overlay && scene && bools == 17 && ints == 5 && choices == 4 && actions == 1);
    for (int f = 0; f < 90; ++f) cb.tick(cb.user, uint32_t(f), 1.0 / 30, f > 10);
    assert(reads == 1);
    pengvin_pre_upscale_frame_t f{};
    f.size = sizeof f;
    scene(0, &f);  // nothing to draw: nothing is touched
    assert(mouseAsked == 90 && !cb.on_mouse);  // the right mouse button, asked for on every tick
    std::puts("pengvin_load_test: ok");
}
