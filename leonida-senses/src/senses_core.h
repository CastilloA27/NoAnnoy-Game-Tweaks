// Leonida Senses: a glow on nearby loot, doors and usable things without Focus, and an exploration Focus that
// runs at full speed, without its time limit, for as long as its buttons are held. Host-agnostic.
#pragma once
#include <atomic>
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
    uint64_t* keepFocus = nullptr;  // set while a request to end exploring Focus must be refused: the player is sprinting
};

enum Kind : uint8_t { kUsable, kCash, kDrugs, kValuables, kWeapons, kCarcasses, kKinds };

enum Style : uint32_t { kSweep, kOutline, kTint, kOutlineTint, kSweepOutline, kStyles };

struct Settings {
    uint32_t style = kSweepOutline;
    float sweep[3] = {1.f, .72f, .25f};
    bool sweepByKind = true;          // the title has one colour for all of them: the front end draws the sweep itself
    bool outlines = true, markers = false, dots = false;  // markers: dots in the world; dots: minimap blips
    int blipSize = 60, blipMost = 10;  // percent; how many at once, nearest first
    uint32_t blipColour = 0;           // 0: by kind, else one of the kinds' colours
    bool show[kKinds] = {true, true, true, true, true, true};
    int range = 50;       // metres
    int brightness = 60;  // percent
    bool fullSpeed = true, slowDriving = true, slowAiming = true, focusMusic = true, slowMusic = true, noLimit = true, hold = true, sprint = true, noTint = true;
};


// Something to draw into the scene: its axes and origin in the world, its box along them. For a DOT only at counts.
// GROW: how far parts may stick out of it, as a gun's magazine, barrel and stock do; 0 along its thickness.
// UP, FLOOR: along its own axes, the way up from the ground and how far up it ends; what is below is not the thing.
// BODY: which of the bodies it is, drawn by its shape instead of its box; -1: none.
struct Mark { float axes[3][3], at[3], lo[3], hi[3], grow[3], up[3], floor, alpha; Kind kind; bool dot; int body; };

// The shape of an animal: rods between its joints, along the axes of its mark. Two ends each: x, y, z, radius.
struct Body {
    static constexpr int kMostParts = 40;
    float ends[kMostParts * 2][4];
    int parts;
    // From joints lying anywhere; WIDTH and LONGEST: its model's.
    static void shape(const float (*joints)[3], int count, float width, float longest, Body& out);
};

class Senses {
public:
    // The music in Focus. Exploring Focus's sound comes with a mix that fades it out; aiming Focus's doesn't.
    enum Music : uint32_t { kTitles, kPlays, kFades };
    Music music() const { return music_; }  // what is wanted now
    void hush(Music want);                  // on the title's audio thread, every update: makes it so
    explicit Senses(const Host& host) : h_(host) {}
    Settings set;  // written by the settings callbacks and read, both on the script thread

    // Every script frame. CHORD: L3 + R3 are both down. KEY: the mod's own hold button is down.
    void tick(double now, bool ready, bool chord, bool key);
    int marks(Mark* out, int cap) const;  // the last tick's
    int bodies(Body* out, int cap) const;
    bool scene = false;  // the front end can draw them into the scene; if not, there is only the sweep

    bool sprintButton = false;  // down now, or moving: about to
    bool aimButton = false;     // the left trigger or the right mouse button is down
    bool focusButton = false;   // any of the title's own Focus buttons is down

    static constexpr int kMaxTargets = 48, kMaxObjects = 512, kMaxMarks = 64, kMaxBodies = 16, kMaxBones = 256;
    static constexpr double kPoll = 0.25, kScan = 0.2, kCombatGrace = 3.0, kAfterFocus = 0.6;
    static constexpr double kHoldTime = 0.35;  // a shorter press is a tap: Focus stays on, as in the game
    static constexpr float kUsableRange = 12.f;

private:
    struct Ped { uint64_t a = 0, b = 0; bool operator!=(const Ped& o) const { return a != o.a || b != o.b; } };
    struct Vec { float x, y, z; };
    struct Entity { uintptr_t at = 0; uint32_t id = 0; uint8_t type = 0; Vec pos{}; };
    struct Target { uint32_t id = 0; Kind kind = kUsable; Vec pos{}; float dist = 0; bool shown = false, seen = false; int dot = 0;
                    Vec stood{}, up{0, 0, 1}; float ground = 0; bool asked = false, onGround = false;  // where it was when the ground was looked for
                    bool fitted = false; float turn[2] = {1, 0}, lo[3] = {}, hi[3] = {}; Body body{}; };  // a body's box: turned about its own up axis (cos, sin)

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
    void tint();
    Music music_ = kTitles;
    alignas(8) uint64_t fade_ = 0;  // hush(): the fading mix, when it was started here; the title clears it if it ends
    bool loggedMusic_ = false;
    void scan(double now);
    Target* offer(const Entity& e, Kind kind, float range);
    int carcasses(float range);
    void fit(const Entity& e, Target& t);
    void outline(Target& t, bool on);
    void drawing(bool on);
    void mark();
    void stand(Target& t, Mark& b);
    void syncDots();
    void dropDot(Target& t);
    void clear(bool world);
    void say(const char* fmt, ...);

    Host h_;
    std::atomic<int> engine_{-1};  // -1 unchecked, 0 off, 1 verified; hush() reads it on the audio thread
    Ped ped_;
    uintptr_t pedAt_ = 0, ability_[2] = {0, 0};
    Vec me_{};
    double nextPoll_ = 0, nextScan_ = 0, lastCombat_ = -1e9, focusSeen_ = -1e9;
    bool playing_ = false, driving_ = false, cutscene_ = false, fight_ = false;
    bool active_[2] = {false, false};
    double aimAt_ = -10;  // when the aim button was last down
    float limit_ = 0;  // the countdown's full value, learnt while Focus is off
    bool chordWas_ = false, keyWas_ = false, startedByChord_ = false, startedByKey_ = false;
    double chordSince_ = 0, sprintAt_ = -1e9;
    bool drawing_ = false;
    float titleColour_[4] = {}, colour_[3] = {};
    Target targets_[kMaxTargets];
    int count_ = 0;
    Mark marks_[kMaxMarks];
    int markCount_ = 0, bodyCount_ = 0;
    Body bodies_[kMaxBodies];
    int blipSize_ = 0;
    uint32_t blipColour_ = 0;  // what the blips now on the map were made with
    unsigned scans_ = 0, faults_ = 0;
    int loggedSpeed_ = -1;
    bool loggedFirst_ = false, loggedLimit_ = false;
};

}  // namespace senses
