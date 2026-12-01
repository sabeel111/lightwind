#pragma once
#include "core/jobs.h"
#include "core/memory.h"
#include "core/position.h"
#include "world/recipe.h"

namespace lw {

constexpr uint32_t world_texels = 4096;  // per side
constexpr uint32_t coarse_texels = 1024; // the drainage grid

// Fields over the whole world, row by row from the north-west (-x, -z) corner.
struct World {
    uint16_t *height = nullptr;
    uint16_t *water = nullptr;          // surface of the water; below ground where there is none
    int16_t *normal = nullptr;          // x and z
    uint8_t *material = nullptr;        // flow, moisture, sky visibility, erosion
    float size = 0, low = 0, range = 0; // metres: a side, the height of 0, and of 65535 above it
    bool sea = false;
    Position centre = {}; // where the world sits; its height must stay 0
};

// Drainage on the coarse grid, kept only for tests.
struct Drainage {
    float *height = nullptr;
    float *area = nullptr;        // square metres draining through each cell
    uint32_t *receiver = nullptr; // where each cell drains; itself at the sea or the edge
};

// Deterministic for a recipe and seed. `drainage` may be null.
bool world_generate(World *w, Arena *a, const Recipe &r, uint32_t seed, Drainage *drainage,
                    Jobs *jobs = nullptr);

// The cache holds exactly what generation would produce.
uint64_t world_key(const Recipe &r, uint32_t seed);
bool world_load(World *w, Arena *a, const char *path, const Recipe &r, uint32_t seed);
bool world_save(const World *w, const char *path, const Recipe &r, uint32_t seed);

// The height of a corner between texels. The drawn mesh, the questions below and physics all
// use these, and split each square from (x, z) to (x + 1, z + 1).
float world_corner(const World *w, int32_t x, int32_t z);
float world_ground(const World *w, const Position &at); // metres
float world_water(const World *w, const Position &at);

// Everything about a place at once, for less than asking one by one.
struct Land {
    float ground, water, moisture, up; // up is the height of the unit normal: 1 on flat land
};
Land world_land(const World *w, const Position &at);

} // namespace lw
