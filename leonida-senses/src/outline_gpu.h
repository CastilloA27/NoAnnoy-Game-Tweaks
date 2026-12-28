// Draws highlights into the title's scene, before upscaling and before its HUD and menus: they are hidden by what stands
// in front of them, move with the frame, and never cover a menu. Vulkan only; no title addresses.
#pragma once
#include <cstdint>

#include "pengvin_mod.h"

namespace outline {

struct View {              // of the frame being drawn
    float axes[3][3];      // the camera's right, up and back in the world
    float at[3];           // where it is
    float sx, sy, jx, jy;  // projection: scales, and the frame's jitter
    float near;
};
struct Thing {
    float axes[3][3], at[3];  // its own axes in the world, its origin
    float lo[3], hi[3];       // its box, along them
    float colour[3], strength;
    uint32_t flags;           // of kOutline, kTint, kDot, kSweep
    float phase;              // kSweep: where the band is, 0 to 1 from corner to corner
    float grow[3];            // how far parts may stick out of the box along each axis; 0 for its thickness
    float up[3], floor;       // the way up along its axes, and how far up the ground ends; no ground if up is 0
    const float (*body)[4];   // kBody: two ends for each of its parts, along its axes, and its radius there; all within its box
    int parts;
};
enum : uint32_t { kOutline = 1, kTint = 2, kDot = 4, kSweep = 8, kBody = 16 };  // kDot: a dot at the origin, seen through everything

constexpr int kMostParts = 1280;  // of all bodies in a frame

// In a pre-upscale hook. WIDTH: pixels at 1440 lines. False: this device or these images can't be used.
bool draw(const pengvin_pre_upscale_frame_t& frame, const View& view, const Thing* things, int count, float width);
const char* problem();  // why draw said no

}  // namespace outline
