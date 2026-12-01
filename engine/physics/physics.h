#pragma once
#include "objects/objects.h"

namespace lw {

// Rigid bodies for what is near the places a game attends to. Everything here belongs to the
// simulation: it depends on what the game asked for, never on the cache, the camera or threads.
struct Physics;

struct PhysicsLimits {
    uint32_t bodies = 65536, pairs = 65536, contacts = 20480;
    size_t scratch = size_t{16} << 20; // what does not fit is allocated, more slowly
};

Physics *physics_create(Objects *o, Arena *a, Jobs *jobs, const PhysicsLimits &limits = {});
void physics_destroy(Physics *p);

void physics_attend(Physics *p, const Position &at); // forgotten after each step
void physics_step(Physics *p, float dt);

bool physics_walk(Physics *p, uint32_t player, Position *feet, float velocity[3],
                  const float want[2], float jump, float dt);
bool physics_hold(Physics *p, uint64_t id, const Position &to, float strength);
bool physics_push(Physics *p, uint64_t id, const float impulse[3]);
bool physics_speed(const Physics *p, uint64_t id, float velocity[3]);
// Tells physics that an object was placed or removed by other means.
void physics_moved(Physics *p, uint64_t id);
// What is looked at, with its real shape. Falls back to spheres away from attended places.
uint64_t physics_look(Physics *p, const Position &from, const float direction[3], float reach,
                      float radius);

struct PhysicsStats {
    uint32_t bodies, awake, ground, fixed, moving, forgotten;
    uint32_t errors; // steps in which a limit was reached
    uint64_t memory; // bytes that Jolt holds
};
PhysicsStats physics_stats(const Physics *p);

// All of its state, to continue exactly from. The objects must be saved and restored as well,
// first. Returns the bytes needed; writes only if they fit.
size_t physics_save(const Physics *p, void *out, size_t room);
bool physics_restore(Physics *p, const void *in, size_t bytes);

} // namespace lw
