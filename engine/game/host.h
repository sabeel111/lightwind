#pragma once
#include "core/memory.h"
#include "game/game.h"
#include "objects/objects.h"
#include "physics/physics.h"

namespace lw {

// Runs one game at a fixed rate, whatever the frame rate.
struct GameHost {
    const LwGame *game = nullptr;
    void *library = nullptr;
    void *before = nullptr, *now = nullptr; // the last two states
    Objects *objects = nullptr;
    Physics *physics = nullptr;
    LwServices services = {};
    uint64_t tick = 0;
    double owed = 0; // seconds not yet simulated
};

bool host_open(GameHost *h, Arena *a, const char *library_path, Objects *objects, Jobs *jobs);
void host_close(GameHost *h);
void host_tick(GameHost *h, const LwInput *inputs, uint32_t players);

// Adds real time. Returns how many ticks to run now. Long pauses are dropped rather than
// caught up with, or a slow machine would fall ever further behind.
uint32_t host_advance(GameHost *h, double seconds);
void host_view(const GameHost *h, uint32_t player, LwView *out);

} // namespace lw
