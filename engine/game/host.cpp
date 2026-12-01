#include "game/host.h"
#include "core/platform.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace lw {
namespace {

GameHost *host(void *e) { return static_cast<GameHost *>(e); }
Objects *of(void *e) { return host(e)->objects; }
Physics *body(void *e) { return host(e)->physics; }

float ground(void *e, const LwPosition *at) { return world_ground(of(e)->world, *at); }
float water(void *e, const LwPosition *at) { return world_water(of(e)->world, *at); }
uint64_t look(void *e, const LwPosition *from, const float direction[3], float reach,
              float radius) {
    return physics_look(body(e), *from, direction, reach, radius);
}
uint32_t near_to(void *e, const LwPosition *at, float radius, uint64_t *ids, uint32_t max) {
    return objects_near(of(e), *at, radius, ids, max);
}
int get(void *e, uint64_t id, LwObject *out) { return objects_get(of(e), id, out); }
int move(void *e, uint64_t id, const LwPosition *to, const float rotation[4]) {
    if (!objects_move(of(e), id, *to, rotation))
        return 0;
    objects_keep(of(e), id);
    physics_moved(body(e), id);
    return 1;
}
int remove(void *e, uint64_t id) {
    if (!objects_remove(of(e), id))
        return 0;
    physics_moved(body(e), id);
    return 1;
}
uint64_t make(void *e, uint32_t kind, const LwPosition *at, const float rotation[4], float scale) {
    const uint64_t id = objects_make(of(e), kind, *at, rotation, scale);
    if (id)
        physics_moved(body(e), id);
    return id;
}
void attend(void *e, const LwPosition *at) { physics_attend(body(e), *at); }
int walk(void *e, uint32_t player, LwPosition *feet, float velocity[3], const float want[2],
         float jump, float dt) {
    return physics_walk(body(e), player, feet, velocity, want, jump, dt);
}
int hold(void *e, uint64_t id, const LwPosition *to, float strength) {
    return physics_hold(body(e), id, *to, strength);
}
int push(void *e, uint64_t id, const float impulse[3]) {
    return physics_push(body(e), id, impulse);
}
int speed(void *e, uint64_t id, float velocity[3]) { return physics_speed(body(e), id, velocity); }

} // namespace

bool host_open(GameHost *h, Arena *a, const char *path, Objects *objects, Jobs *jobs) {
    *h = {};
    h->library = os_library_open(path);
    if (!h->library) {
        std::fprintf(stderr, "game: cannot load %s\n", path);
        return false;
    }
    const auto entry = reinterpret_cast<LwGetGame>(os_library_symbol(h->library, "lw_game"));
    const LwGame *g = entry ? entry() : nullptr;
    if (!g || g->version != LW_GAME_VERSION || !g->state_bytes || !g->start || !g->step ||
        !g->view) {
        std::fprintf(stderr, "game: %s is not a game for this version of the engine\n", path);
        host_close(h);
        return false;
    }
    h->before = arena_push(a, g->state_bytes, 16);
    h->now = arena_push(a, g->state_bytes, 16);
    if (!h->before || !h->now) {
        host_close(h);
        return false;
    }
    h->game = g;
    h->objects = objects;
    h->physics = physics_create(objects, a, jobs);
    if (!h->physics) {
        host_close(h);
        return false;
    }
    h->services = {h,      objects->world->centre,
                   ground, water,
                   look,   near_to,
                   get,    move,
                   remove, make,
                   attend, walk,
                   hold,   push,
                   speed};
    std::memset(h->now, 0, g->state_bytes);
    g->start(h->now, &h->services);
    std::memcpy(h->before, h->now, g->state_bytes);
    return true;
}

void host_close(GameHost *h) {
    physics_destroy(h->physics);
    if (h->library)
        os_library_close(h->library);
    *h = {};
}

void host_tick(GameHost *h, const LwInput *inputs, uint32_t players) {
    std::memcpy(h->before, h->now, h->game->state_bytes);
    h->game->step(h->now, inputs, players, &h->services, 1.0f / LW_TICKS_PER_SECOND);
    physics_step(h->physics, 1.0f / LW_TICKS_PER_SECOND);
    h->tick++;
}

uint32_t host_advance(GameHost *h, double seconds) {
    constexpr double step = 1.0 / LW_TICKS_PER_SECOND;
    h->owed = std::min(h->owed + std::max(seconds, 0.0), 0.25);
    const auto ticks = static_cast<uint32_t>(h->owed / step);
    h->owed -= ticks * step;
    return ticks;
}

void host_view(const GameHost *h, uint32_t player, LwView *out) {
    std::memset(out, 0, sizeof *out);
    const auto between = static_cast<float>(h->owed * LW_TICKS_PER_SECOND);
    h->game->view(h->before, h->now, std::clamp(between, 0.0f, 1.0f), player, out);
    out->label[sizeof out->label - 1] = 0;
}

} // namespace lw
