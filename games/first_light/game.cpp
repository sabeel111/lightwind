// First Light: fly over the island, or walk on it.
#include "game/game.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

struct Player {
    float position[3], velocity[3];
    float yaw, pitch, speed;
    uint32_t walking;
};

struct State {
    Player players[LW_MAX_PLAYERS];
    float sun; // degrees along its path: 0 rises, 180 sets
    uint32_t passing;
};

constexpr float eye = 1.75f;

float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float lerp(float a, float b, float t) { return a + (b - a) * t; }

float surface(const LwServices *s, float x, float z) {
    return fmaxf(s->ground(s->engine, x, z), s->water(s->engine, x, z));
}

void start(void *state, const LwServices *s) {
    auto *g = static_cast<State *>(state);
    for (Player &p : g->players) {
        p.position[0] = -567;
        p.position[2] = 2953;
        p.position[1] = surface(s, p.position[0], p.position[2]) + 40;
        p.yaw = 0.08f;
        p.speed = 40;
    }
    g->sun = 34;
}

void move(Player *p, const LwInput *in, const LwServices *s, float dt) {
    p->yaw += in->look[0] * .0022f;
    p->pitch = clamp(p->pitch - in->look[1] * .0022f, -1.55f, 1.55f);
    if (in->wheel != 0)
        p->speed = clamp(p->speed * powf(1.2f, in->wheel), 2, 800);
    if (lw_bit(in->pressed, LW_KEY_G))
        p->walking = !p->walking;
    auto axis = [in](int more, int less) {
        return static_cast<float>(lw_bit(in->held, more) - lw_bit(in->held, less));
    };
    const float f = axis(LW_KEY_W, LW_KEY_S), r = axis(LW_KEY_D, LW_KEY_A),
                u = axis(LW_KEY_SPACE, LW_KEY_LEFT_CTRL);
    const float cy = cosf(p->yaw), sy = sinf(p->yaw);
    const float cp = p->walking ? 1 : cosf(p->pitch), sp = p->walking ? 0 : sinf(p->pitch);
    float speed = p->walking ? 4.5f : p->speed;
    if (lw_bit(in->held, LW_KEY_LEFT_SHIFT))
        speed *= p->walking ? 2.2f : 6.0f;
    const float want[3] = {(sy * cp * f + cy * r) * speed, (sp * f + (p->walking ? 0 : u)) * speed,
                           (-cy * cp * f + sy * r) * speed};
    for (int i = 0; i < 3; i++) {
        p->velocity[i] += (want[i] - p->velocity[i]) * (1 - expf(-dt * 9));
        p->position[i] += p->velocity[i] * dt;
    }
    const float floor = surface(s, p->position[0], p->position[2]) + eye;
    if (p->walking)
        p->position[1] += (floor - p->position[1]) * (1 - expf(-dt * 14));
    p->position[1] = clamp(p->position[1], floor - (p->walking ? .6f : 0), 20000);
}

void step(void *state, const LwInput *inputs, uint32_t players, const LwServices *s, float dt) {
    auto *g = static_cast<State *>(state);
    for (uint32_t i = 0; i < players && i < LW_MAX_PLAYERS; i++) {
        move(&g->players[i], &inputs[i], s, dt);
        if (lw_bit(inputs[i].pressed, LW_KEY_T))
            g->passing = !g->passing;
        g->sun += 12 * dt *
                  static_cast<float>(lw_bit(inputs[i].held, LW_KEY_RIGHT_BRACKET) -
                                     lw_bit(inputs[i].held, LW_KEY_LEFT_BRACKET));
    }
    if (g->passing)
        g->sun += 1.5f * dt;
    g->sun = g->sun > 190 ? -10 : g->sun < -10 ? 190 : g->sun;
}

void view(const void *before, const void *now, float between, uint32_t player, LwView *out) {
    const auto *a = static_cast<const State *>(before), *b = static_cast<const State *>(now);
    const Player &p = a->players[player], &q = b->players[player];
    for (int i = 0; i < 3; i++)
        out->position[i] = lerp(p.position[i], q.position[i], between);
    out->yaw = lerp(p.yaw, q.yaw, between);
    out->pitch = lerp(p.pitch, q.pitch, between);
    out->sun_elevation = b->sun * 0.01745329252f;
    out->sun_azimuth = 130 * 0.01745329252f;
    snprintf(out->label, sizeof out->label, "%s | G walk or fly | [ ] sun | T time",
             q.walking ? "walking" : "flying");
}

const LwGame game = {LW_GAME_VERSION, sizeof(State), "First Light", start, step, view};

} // namespace

extern "C" LW_EXPORT const LwGame *lw_game(void) { return &game; }
