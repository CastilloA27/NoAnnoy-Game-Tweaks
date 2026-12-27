// Leonida Senses: a glow on nearby loot, doors and usable things without Focus, and an exploration Focus that
// runs at full speed, without its time limit, for as long as its buttons are held. Host-agnostic.
#pragma once
#include <cstddef>
#include <cstdint>

namespace senses {

struct Host {
    // A native by its 64-bit id; argument and result cells as the script VM passes them (Ped and Vector3 are two cells).
    bool (*call)(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, size_t retc);
    bool (*read)(uintptr_t addr, void* out, size_t len);
    bool (*write)(uintptr_t addr, const void* data, size_t len);
    bool (*callWin64)(uintptr_t func, const uint64_t* args, size_t argc, uint64_t* rax);
    // The title's object query (it takes a float, which callWin64 can't pass): objects around CENTER, -1 on a fault.
    int (*query)(uintptr_t func, const float center[4], float radius, void** out, int cap);
    uintptr_t titleBase;  // 0: unknown build, everything stays off
    void (*log)(const char* text);
};

enum Kind : uint8_t { kUsable, kCash, kDrugs, kValuables, kWeapons, kKinds };

enum Style : uint32_t { kSweep, kOutline, kBrackets, kBox, kSweepOutline, kStyles };

struct Settings {
    uint32_t style = kSweep;
    float sweep[3] = {1.f, .72f, .25f};
    bool outlines = true, markers = true, dots = true;
    bool show[kKinds] = {true, true, true, true, true};
    int range = 20;       // metres
    int brightness = 60;  // percent
    bool fullSpeed = true, slowDriving = true, noLimit = true, hold = true;
};

struct Marker { float x, y, alpha; Kind kind; };  // x, y: fractions of the screen

// A target's bounds on screen. at: the box's corners (bit 0: x, 1: y, 2: z); hull: the ones around its silhouette, in order.
struct Shape { float at[8][2]; uint8_t hull[8]; int hulls; float alpha; Kind kind; };

class Senses {
public:
    explicit Senses(const Host& host) : h_(host) {}
    Settings set;  // written by the settings callbacks, read on the script thread

    // Every script frame. CHORD: L3 + R3 are both down. KEY: the mod's own hold button is down.
    void tick(double now, bool ready, bool chord, bool key);
    int markers(Marker* out, int cap) const;  // the last tick's
    int shapes(Shape* out, int cap) const;

    static constexpr int kMaxTargets = 48, kMaxObjects = 512, kMaxMarkers = 12, kMaxShapes = 16, kMaxDots = 10;
    static constexpr double kPoll = 0.25, kScan = 0.2, kCombatGrace = 3.0, kAfterFocus = 0.6;
    static constexpr double kHoldTime = 0.35;  // a shorter press is a tap: Focus stays on, as in the game
    static constexpr float kUsableRange = 12.f;

private:
    struct Ped { uint64_t a = 0, b = 0; bool operator!=(const Ped& o) const { return a != o.a || b != o.b; } };
    struct Vec { float x, y, z; };
    struct Entity { uintptr_t at = 0; uint32_t id = 0; uint8_t type = 0; Vec pos{}; };
    struct Target { uint32_t id = 0; Kind kind = kUsable; Vec pos{}; float dist = 0; bool shown = false, seen = false; int dot = 0; };

    bool verify();
    uint64_t win64(uintptr_t rva, const uint64_t* args, size_t argc, bool& ok);
    uint64_t native(uint64_t id, const uint64_t* args = nullptr, size_t argc = 0);
    bool flag(uint64_t id, const uint64_t* args = nullptr, size_t argc = 0) { return native(id, args, argc) & 0xFF; }
    bool entityAt(uintptr_t at, Entity& e);
    bool entityById(uint32_t id, Entity& e);
    bool combat(double now);
    void poll(double now);
    bool abilities();
    void focus(double now, bool chord, bool key);
    void scan(double now);
    void offer(const Entity& e, Kind kind, float range);
    void outline(Target& t, bool on);
    void drawing(bool on);
    void project();
    void projectShapes();
    bool onScreen(const Vec& v, float& x, float& y);
    void syncDots();
    void dropDot(Target& t);
    void clear(bool world);
    void say(const char* fmt, ...);

    Host h_;
    int engine_ = -1;  // -1 unchecked, 0 off, 1 verified
    Ped ped_;
    uintptr_t pedAt_ = 0, ability_[2] = {0, 0};
    Vec me_{};
    double nextPoll_ = 0, nextScan_ = 0, lastCombat_ = -1e9, focusSeen_ = -1e9;
    bool playing_ = false, driving_ = false, cutscene_ = false, fight_ = false;
    bool active_[2] = {false, false};
    float limit_ = 0;  // the countdown's full value, learnt while Focus is off
    bool chordWas_ = false, keyWas_ = false, startedByChord_ = false, startedByKey_ = false;
    double chordSince_ = 0;
    bool drawing_ = false;
    float titleColour_[4] = {}, colour_[3] = {};
    Target targets_[kMaxTargets];
    int count_ = 0;
    Marker markers_[kMaxMarkers];
    int markerCount_ = 0;
    Shape shapes_[kMaxShapes];
    int shapeCount_ = 0;
    unsigned scans_ = 0, faults_ = 0;
    int loggedSpeed_ = -1;
    bool loggedFirst_ = false, loggedLimit_ = false;
};

}  // namespace senses
