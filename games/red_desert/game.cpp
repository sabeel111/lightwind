// Red Desert: drift over the sand in a glider that keeps its speed and cannot stop.
#include "game/game.h"
#include <math.h>
#include <stdio.h>

namespace {

struct Glider {
    float position[3];
    float yaw, pitch, bank, speed;
};

struct State {
    Glider gliders[LW_MAX_PLAYERS];
    float hours;
};

float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void start(void *state, const LwServices *s) {
    auto *g = static_cast<State *>(state);
    for (int i = 0; i < LW_MAX_PLAYERS; i++) {
        Glider &p = g->gliders[i];
        p.position[0] = -2600 + 30 * static_cast<float>(i % 8);
        p.position[2] = 3800 + 30 * static_cast<float>(i / 8);
        p.position[1] = s->ground(s->engine, p.position[0], p.position[2]) + 120;
        p.yaw = 0.6f;
        p.speed = 45;
    }
    g->hours = 7.5f;
}

void step(void *state, const LwInput *inputs, uint32_t players, const LwServices *s, float dt) {
    auto *g = static_cast<State *>(state);
    for (uint32_t i = 0; i < players && i < LW_MAX_PLAYERS; i++) {
        const LwInput &in = inputs[i];
        Glider &p = g->gliders[i];
        const int turn = lw_bit(in.held, LW_KEY_D) - lw_bit(in.held, LW_KEY_A);
        const int lift = lw_bit(in.held, LW_KEY_S) - lw_bit(in.held, LW_KEY_W);
        p.bank += (static_cast<float>(turn) - p.bank) * clamp(dt * 3, 0, 1);
        p.yaw += p.bank * dt * 0.8f + in.look[0] * .0012f;
        p.pitch = clamp(p.pitch + static_cast<float>(lift) * dt * 0.7f - in.look[1] * .0012f, -1.2f,
                        0.8f);
        // Diving gains speed and climbing spends it.
        p.speed = clamp(p.speed - sinf(p.pitch) * 9.8f * dt - (p.speed - 40) * 0.05f * dt, 18, 140);
        p.position[0] += sinf(p.yaw) * cosf(p.pitch) * p.speed * dt;
        p.position[1] += sinf(p.pitch) * p.speed * dt;
        p.position[2] -= cosf(p.yaw) * cosf(p.pitch) * p.speed * dt;
        const float floor = s->ground(s->engine, p.position[0], p.position[2]) + 4;
        if (p.position[1] < floor) {
            p.position[1] = floor;
            p.pitch = p.pitch < 0.1f ? 0.1f : p.pitch;
        }
    }
    g->hours += dt / 60; // a day takes 24 minutes
    if (g->hours > 18.5f)
        g->hours = 5.5f;
}

void view(const void *before, const void *now, float between, uint32_t player, LwView *out) {
    const Glider &a = static_cast<const State *>(before)->gliders[player];
    const Glider &b = static_cast<const State *>(now)->gliders[player];
    auto mix = [between](float x, float y) { return x + (y - x) * between; };
    for (int i = 0; i < 3; i++)
        out->position[i] = mix(a.position[i], b.position[i]);
    out->yaw = mix(a.yaw, b.yaw);
    out->pitch = mix(a.pitch, b.pitch);
    const float hours = static_cast<const State *>(now)->hours;
    out->sun_elevation = (hours - 6) / 12 * 3.14159265f;
    out->sun_azimuth = 1.8f;
    snprintf(out->label, sizeof out->label, "gliding at %.0f m/s | WASD",
             static_cast<double>(b.speed));
}

const LwGame game = {LW_GAME_VERSION, sizeof(State), "Red Desert", start, step, view};

} // namespace

extern "C" LW_EXPORT const LwGame *lw_game(void) { return &game; }
