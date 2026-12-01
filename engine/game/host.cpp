#include "game/host.h"
#include "core/platform.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace lw {
namespace {

float ground(void *engine, float x, float z) {
    return world_ground(static_cast<const World *>(engine), x, z);
}
float water(void *engine, float x, float z) {
    return world_water(static_cast<const World *>(engine), x, z);
}

} // namespace

bool host_open(GameHost *h, Arena *a, const char *path, const World *w) {
    *h = {};
    h->library = os_library_open(path);
    if (!h->library) {
        std::fprintf(stderr, "game: cannot load %s\n", path);
        return false;
    }
    const auto get = reinterpret_cast<LwGetGame>(os_library_symbol(h->library, "lw_game"));
    const LwGame *g = get ? get() : nullptr;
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
    h->services = {const_cast<World *>(w), ground, water};
    std::memset(h->now, 0, g->state_bytes);
    g->start(h->now, &h->services);
    std::memcpy(h->before, h->now, g->state_bytes);
    return true;
}

void host_close(GameHost *h) {
    if (h->library)
        os_library_close(h->library);
    *h = {};
}

void host_tick(GameHost *h, const LwInput *inputs, uint32_t players) {
    std::memcpy(h->before, h->now, h->game->state_bytes);
    h->game->step(h->now, inputs, players, &h->services, 1.0f / LW_TICKS_PER_SECOND);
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
