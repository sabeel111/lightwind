#pragma once
#include "engine/engine.h"

namespace lw {

constexpr uint32_t max_cameras = 16;

struct NamedCamera {
    char name[32];
    Camera camera;
    float velocity[3]; // metres per second, for flights
};

// A plain text file, one setting a line. `#` starts a comment.
//   seed 1
//   sun ELEVATION AZIMUTH            degrees
//   camera NAME X Y Z YAW PITCH      degrees; Y is above the ground or water
//   fly NAME X Y Z YAW PITCH VX VY VZ
struct Scene {
    uint32_t seed = 1;
    float sun_elevation = 28, sun_azimuth = 235;
    NamedCamera cameras[max_cameras];
    uint32_t camera_count = 0;
};

bool scene_load(Scene *s, const char *path); // says what is wrong, and on which line

// The world for a seed, from the cache when it is there.
bool world_open(World *w, Arena *a, uint32_t seed, const char *cache_directory);

} // namespace lw
