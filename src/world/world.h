#pragma once
#include "core/memory.h"

namespace lw {

constexpr uint32_t world_texels = 4096;  // per side
constexpr float world_size = 16384.0f;   // metres per side, centred on the origin
constexpr float world_low = -200.0f;     // height of a zero texel
constexpr float world_range = 2200.0f;   // height spanned by 16 bits
constexpr uint32_t coarse_texels = 1024; // the drainage grid

// Fields over the whole world, row by row from the north-west (-x, -z) corner.
struct World {
    uint16_t *height = nullptr;
    uint16_t *water = nullptr;   // surface of the water; below ground where there is none
    int16_t *normal = nullptr;   // x and z
    uint8_t *material = nullptr; // flow, moisture, sky visibility, erosion
    float spawn[3] = {};
    float spawn_yaw = 0;
};

// Drainage on the coarse grid, kept only for tests.
struct Drainage {
    float *height = nullptr;
    float *area = nullptr;        // square metres draining through each cell
    uint32_t *receiver = nullptr; // where each cell drains; itself at the sea or the edge
};

// Deterministic for a seed. `drainage` may be null.
bool world_generate(World *w, Arena *a, uint32_t seed, Drainage *drainage);

// The cache holds exactly what generation would produce.
bool world_load(World *w, Arena *a, const char *path, uint32_t seed);
bool world_save(const World *w, const char *path, uint32_t seed);

float world_ground(const World *w, float x, float z); // metres
float world_water(const World *w, float x, float z);

} // namespace lw
