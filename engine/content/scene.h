#pragma once
#include "core/position.h"

namespace lw {

// Where the eye is. Yaw 0 looks north (-z). Radians.
struct Camera {
    Position position = {};
    float yaw = 0, pitch = 0;
};

constexpr uint32_t max_cameras = 16;

struct NamedCamera {
    char name[32];
    Camera camera;     // its position is unused: see `offset`
    float offset[3];   // from the centre of the world; y is above the ground or water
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

} // namespace lw
