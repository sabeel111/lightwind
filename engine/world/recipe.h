#pragma once
#include <cstdint>

namespace lw {

constexpr uint32_t max_ranges = 8;

// Everything that makes one world differ from another, read from a game's world.txt. The
// defaults are a flat, dry plain. Units are metres, except where a comment says otherwise;
// "span" means a fraction of half the world.
struct Recipe {
    float size = 16384;            // metres a side
    float low = -200;              // the lowest height that can be stored
    float range = 2200;            // the height stored above that
    float sea = 0;                 // 1 for a sea at height 0, around and inside the world
    float coast[3] = {9, 0, 0};    // radius in spans, roughness, warp
    float plain = 0.01f;           // how fast flat land rises, against 1 for a mountain
    float hills[3] = {0, 4, 3};    // rise, frequency, how rare high ones are
    float rise = 80;               // height of everything
    float steep[2] = {0.6f, 1.2f}; // the steepest slopes of soft and of hard ground
    float creep = 0.45f;           // how much soil rounds the land, 0 to 1
    float steps[3] = {90, 40, 22}; // erosion at 256, 512 and 1024 cells a side
    float rough[2] = {0.6f, 13};   // small bumps on flat and on steep ground
    float river[4] = {1e12f, 1.6f, 0.0021f, 24}; // area that starts one, half width, its
                                                 // growth with the root of area, bank rise
    float moisture[4] = {0.1f, 0, 0, 0.2f};      // base, from flow, from rivers, patchiness
    uint32_t range_count = 0;
    float ranges[max_ranges][6] = {}; // direction x, z, offset, bend, sharpness, rise
};

// Each place a layer may appear is limited by four ramps, from 0 at `a` to 1 at `b`.
// Where a is above b the ramp falls instead. Mirrors Layer in terrain_ps.slang.
constexpr uint32_t max_layers = 16;
struct MaterialLayer {
    float low[4];    // color, linear; w: how strongly the layer covers, 0 to 1
    float high[4];   // a second color, mixed in by noise; w: which noise, 0 to 5
    float wet[4];    // a, b, noise strength, bumpiness
    float height[4]; // a, b, noise strength, how much fine detail shades it
    float slope[4];  // a, b, noise strength, 0
    float river[4];  // a, b, noise strength, 0: 1 at a river, 0 far from one
};

struct Materials {
    MaterialLayer layers[max_layers] = {};
    uint32_t count = 0;
};

} // namespace lw
