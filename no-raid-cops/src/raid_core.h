// No Raid Cops: holds the wanted level off while the player is inside a gang hideout (a compound activity).
// The PengVIn front end supplies the native call.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nrc {

struct Host {
    // Calls a native by its 64-bit id with ARGC argument cells; RET (may be null) gets up to RETC result cells.
    // Only from the game's script thread.
    bool (*call)(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc);
    void (*log)(const char* text);
    void (*notify)(const char* text);  // may be null
};

class RaidGuard {
public:
    explicit RaidGuard(const Host& host) : h_(host) {}
    // Every script frame, NOW in seconds.
    void tick(double now);
    void setEnabled(bool on) { enabled_ = on; }
    void setNotify(bool on) { notify_ = on; }
    bool enabled() const { return enabled_; }
    bool armed() const { return armed_; }
    // Lets go of everything it holds (toggle off, unload).
    void release(const char* why);

    static constexpr double kScanEvery = 0.25;  // compound check
    static constexpr double kGrace = 10.0;      // keeps holding after the player leaves the area: reports arrive late
    static constexpr double kMaxEvery = 0.5;    // max wanted level re-assert

private:
    struct Ped { uint64_t a = 0, b = 0; bool valid() const { return a || b; } };
    Ped me();
    bool playing();
    int wanted(Ped p);
    bool inCompound();
    uint32_t runningCompound();  // a compound script's hash, 1 when the thread list is unreadable, 0 for none
    bool cap(int& level);  // the max wanted level; false when the title didn't answer
    void arm(uint32_t script);
    void hold(Ped p, double now);
    void disarm(Ped p, const char* why);
    uint64_t call1(uint64_t id, const uint64_t* args = nullptr, size_t argc = 0);
    void say(const char* fmt, ...);

    Host h_;
    bool enabled_ = true, notify_ = false;
    bool armed_ = false, inside_ = false, threadListWarned_ = false, threadListLogged_ = false;
    double nextScan_ = 0, lastInside_ = -1e9, nextMax_ = 0;
    int savedMax_ = -1;  // the last cap that wasn't our 0; 0: it was 0 all along, -1: unknown
    int owed_ = 0;  // a max wanted level the title refused to take back: tried again every tick
    uint32_t script_ = 0;
};

const char* compoundName(uint32_t hash);  // known name or nullptr
bool isCompoundScript(uint32_t hash);

}  // namespace nrc
