// Well Fed: the food and drink buffs (health, stamina and Focus) kept on for the whole session, and hunger held off by
// refreshing the time of the leads' last meal, as eating a snack does. Focus drained outside combat is put back. Host-agnostic; the PengVIn front end supplies natives and title memory.
#pragma once
#include <cstddef>
#include <cstdint>

namespace wellfed {

struct Host {
    // A native by its 64-bit id; argument and result cells as the script VM passes them (a Ped is two cells).
    bool (*call)(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc);
    // Guarded title-memory read and a Win64 call into the title; both only from the script thread.
    bool (*read)(uintptr_t addr, void* out, size_t len);
    bool (*write)(uintptr_t addr, const void* data, size_t len);
    bool (*callWin64)(uintptr_t func, const uint64_t* args, size_t argc, uint64_t* rax);
    uintptr_t titleBase;  // 0: no engine reads (boost and hunger checks fall back or stay off)
    void (*log)(const char* text);
};

enum Boost { kHealth, kStamina, kFocus, kBoosts };

class WellFed {
public:
    explicit WellFed(const Host& host) : h_(host) {}
    // Every script frame. READY: the host says the player's script is up.
    void tick(double now, bool ready);
    void setBuffs(bool on);
    void setNoHunger(bool on);
    void setKeepFocus(bool on);
    bool buffs() const { return buffs_; }
    bool noHunger() const { return noHunger_; }
    bool engine() const { return engine_ == 1; }

    static constexpr double kPoll = 0.5;       // player checks
    static constexpr double kSettle = 3.0;     // after a load, switch or respawn: wait this long with the player steady
    static constexpr double kMaintain = 2.0;   // boost check
    static constexpr double kRetry = 5.0;      // one boost re-applied at most this often
    static constexpr double kHungerPoll = 1.0;
    static constexpr int kMealRefresh = 4 * 3600;  // game seconds since the last meal; the game says hungry at 28 h
    static constexpr double kSearchRetry = 5.0;    // between full searches for the meal records, doubling to 60 s
    static constexpr size_t kChunk = 64u << 10;    // bytes the search reads at a time
    static constexpr double kCombatGrace = 3.0;    // a lull this short is still the same fight
    static constexpr float kFocusJump = 0.1f;      // of the meter in one frame: set by the game, not drained
    static constexpr float kHungryRecharge = 0.25f;  // what gamemodes sets while the lead is hungry (1.0 when fed)

private:
    struct Ped { uint64_t a = 0, b = 0; bool valid() const { return a || b; } bool operator!=(const Ped& o) const { return a != o.a || b != o.b; } };
    struct Stats { int health = 0, maxHealth = 0; float stamina = 0, maxStamina = 0, focus = -1, healthRecharge = -1; int flags = -1; };

    Ped me();
    bool steady(Ped p, bool& dead);
    void apply(Ped p, bool silent, const bool which[kBoosts]);
    void maintain(Ped p, double now);
    void hunger(Ped p, double now);
    bool probeHungerField(Ped p, uintptr_t addr, float v);
    Stats stats(Ped p);
    void logStats(const char* when, const Stats& s);

    // The leads' meal records in the story VM's memory (gamemodes' character objects).
    struct Arena { uintptr_t base = 0, size = 0; bool has(uintptr_t p, size_t n) const { return p >= base && n <= size && p - base <= size - n; } };
    struct Lead { uintptr_t entry = 0, owner = 0; };  // the character map's entry, and the object it pointed to
    struct Meal { uintptr_t slot = 0; int32_t clock = 0, time = 0; bool held = false, hungry = false; };
    Arena arena();
    void searchStep(double now);
    void inspectMap(uintptr_t map);
    bool resolve(int who, uintptr_t entry, uintptr_t& owner);
    bool meal(uintptr_t owner, Meal& m);
    void feed(double now);
    void forgetMeals();

    struct Meter { float level = -1; bool active = false; };  // level: what to hold, -1 unknown
    void holdFocus(Ped p, double now);
    bool inCombat(Ped p, double now);
    float focusMax(Ped p, int slot);
    void forgetFocus() { meters_[0] = meters_[1] = {}; }
    template <class T> bool at(uintptr_t p, T& out) { return arena_.has(p, sizeof out) && h_.read(p, &out, sizeof out); }

    // Engine reads (title build 1.0.2.1 only, checked once).
    bool verifyEngine();
    uintptr_t pedPointer(Ped p);
    int boostFlags(uintptr_t ped);  // bit per Boost, -1 unreadable
    bool healthRechargeAddr(uintptr_t ped, uintptr_t& addr);
    bool readFloat(uintptr_t addr, float& out);
    uint64_t win64(uintptr_t rva, const uint64_t* args, size_t argc, bool& ok);
    uint64_t call1(uint64_t id, const uint64_t* args = nullptr, size_t argc = 0);
    float callFloat(uint64_t id, const uint64_t* args, size_t argc);
    void say(const char* fmt, ...);

    Host h_;
    bool buffs_ = true, noHunger_ = true, keepFocus_ = true;
    int engine_ = -1;  // -1 unchecked, 0 unsupported, 1 verified
    Ped ped_;
    bool pending_ = true;  // apply the session buffs once the player is steady
    double steadySince_ = -1, nextPoll_ = 0, nextMaintain_ = 0, nextHunger_ = 0;
    double lastRetry_[kBoosts] = {-1e9, -1e9, -1e9};
    unsigned reapplied_[kBoosts] = {0, 0, 0};
    bool hungerHeld_ = false;  // we lifted the 0.25 penalty and it is still lifted
    unsigned hungerLifts_ = 0;
    bool hungerWarned_ = false;
    Arena arena_;
    Lead leads_[2], found_[2];
    bool ambiguous_[2] = {false, false};
    bool searching_ = false, wasHungry_[2] = {false, false}, reported_[2] = {false, false};
    uintptr_t searchAt_ = 0;
    double nextSearch_ = 0, searchPause_ = kSearchRetry;
    unsigned meals_ = 0, searches_ = 0;
    uint64_t chunk_[kChunk / 8];  // search buffer
    Meter meters_[2];
    double lastCombat_ = -1e9, lastHold_ = -1e9;
    unsigned holds_ = 0;
    bool holdWarned_ = false;
    int hungerField_ = -1;  // per ped: -1 unchecked, 0 the read-out doesn't follow the native (fix off), 1 confirmed
};

}  // namespace wellfed
