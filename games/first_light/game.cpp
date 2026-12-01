// First Light: a robot on an island. Walk, fly, lift things and throw them.
#include "game/game.h"
#include "robot.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

struct Player {
    LwPosition position;
    float velocity[3];
    float yaw, pitch, speed;
    uint32_t walking, unused;
    uint64_t carried, looked_at;  // objects, or 0
    float carry_distance, strain; // how far behind what is carried is, in metres
    uint32_t standing, too_heavy;
    // How the robot looks, which follows from how it moves.
    float facing, stride, pace, air, carry, back;
    uint32_t close, seen; // looking out of its eyes; and whether anyone has played it
    char name[32];        // of either
};

struct State {
    Player players[LW_MAX_PLAYERS];
    float sun; // degrees along its path: 0 rises, 180 sets
    uint32_t passing;
    float seconds, unused;
};

constexpr float eye = 1.75f;
// Where the camera hangs, in metres from the head.
constexpr float behind = 4.6f, aside = .6f, over = .15f;

float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float lerp(float a, float b, float t) { return a + (b - a) * t; }

float surface(const LwServices *s, const LwPosition &p) {
    return fmaxf(s->ground(s->engine, &p), s->water(s->engine, &p));
}

void start(void *state, const LwServices *s) {
    auto *g = static_cast<State *>(state);
    for (Player &p : g->players) {
        p.position = s->centre;
        lw_move(&p.position, -539, 0, 2955);
        lw_set_height(&p.position, surface(s, p.position) + eye + .1f);
        p.walking = 1;
        p.yaw = 0.08f;
        p.speed = 40;
        p.facing = p.yaw;
        p.back = behind;
    }
    g->sun = 34;
}

void move(Player *p, uint32_t number, const LwInput *in, const LwServices *s, float dt) {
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
    if (p->walking) {
        LwPosition feet = p->position;
        lw_move(&feet, 0, -eye, 0);
        const float flat[2] = {want[0], want[2]};
        p->standing =
            static_cast<uint32_t>(s->walk(s->engine, number, &feet, p->velocity, flat,
                                          lw_bit(in->pressed, LW_KEY_SPACE) ? 4.6f : 0, dt));
        // Never under the world, whatever happens.
        const float floor = s->ground(s->engine, &feet);
        if (lw_height(&feet) < floor - .5f) {
            lw_set_height(&feet, floor);
            p->velocity[1] = 0;
        }
        // Deep water carries them, with their head above it.
        const float afloat = s->water(s->engine, &feet) - 1.25f;
        if (lw_height(&feet) < afloat) {
            lw_set_height(&feet, lw_height(&feet) + fminf(afloat - lw_height(&feet), 2.5f * dt));
            p->velocity[1] = fmaxf(p->velocity[1], 0);
            p->velocity[0] *= 1 - 2.5f * dt;
            p->velocity[2] *= 1 - 2.5f * dt;
        }
        p->position = feet;
        lw_move(&p->position, 0, eye, 0);
    } else {
        for (int i = 0; i < 3; i++)
            p->velocity[i] += (want[i] - p->velocity[i]) * (1 - expf(-dt * 9));
        lw_move(&p->position, p->velocity[0] * dt, p->velocity[1] * dt, p->velocity[2] * dt);
        lw_set_height(&p->position,
                      clamp(lw_height(&p->position), surface(s, p->position) + eye, 20000));
    }
    s->attend(s->engine, &p->position);
}

// Look at something and press E to pick it up, if you are strong enough. E again lets go, and F
// throws. B drops a heap of stones to play with.
void handle(Player *p, const LwInput *in, const LwServices *s) {
    constexpr float strength = 700; // newtons: about 70 kg held up
    const float d[3] = {sinf(p->yaw) * cosf(p->pitch), sinf(p->pitch),
                        -cosf(p->yaw) * cosf(p->pitch)};
    LwObject o;
    if (p->carried && !s->get(s->engine, p->carried, &o))
        p->carried = 0; // someone else removed it
    p->looked_at = p->carried ? 0 : s->look(s->engine, &p->position, d, 5, 0.06f);
    const bool use = lw_bit(in->pressed, LW_KEY_E);
    if (!p->carried && p->looked_at && s->get(s->engine, p->looked_at, &o)) {
        strncpy(p->name, o.name, sizeof p->name - 1);
        if (use) {
            p->carried = p->looked_at;
            p->looked_at = 0;
            p->carry_distance = 1.3f + o.radius;
        }
    } else if (p->carried) {
        LwPosition at = p->position;
        lw_move(&at, d[0] * p->carry_distance, d[1] * p->carry_distance - .2f,
                d[2] * p->carry_distance);
        p->too_heavy = o.mass * 9.81f > strength;
        float away[3];
        lw_between(&o.position, &at, away);
        p->strain = sqrtf(away[0] * away[0] + away[1] * away[1] + away[2] * away[2]);
        const bool held = s->hold(s->engine, p->carried, &at, strength);
        if (held && lw_bit(in->pressed, LW_KEY_F)) {
            const float push = fminf(o.mass * 14, 420);
            const float impulse[3] = {d[0] * push, d[1] * push + push * .12f, d[2] * push};
            s->push(s->engine, p->carried, impulse);
            p->carried = 0;
        } else if (use || !held || p->strain > 2.5f) // too heavy or stuck: it slips away
            p->carried = 0;
    } else
        memset(p->name, 0, sizeof p->name);
    if (lw_bit(in->pressed, LW_KEY_B))
        for (int i = 0; i < 20; i++) {
            LwPosition at = p->position;
            lw_move(&at, d[0] * 6 + static_cast<float>(i % 4 - 2) * .7f,
                    3 + static_cast<float>(i / 4) * .8f,
                    d[2] * 6 + static_cast<float>(i % 3 - 1) * .7f);
            const float turn = static_cast<float>(i), q[4] = {0, sinf(turn), 0, cosf(turn)};
            s->make(s->engine, 0, &at, q, 0.5f + static_cast<float>(i % 5) * .12f);
        }
}

// Turns the shorter way round.
float toward(float from, float to, float t) {
    float d = fmodf(to - from, 6.2831853f);
    d = d > 3.14159265f ? d - 6.2831853f : d < -3.14159265f ? d + 6.2831853f : d;
    return from + d * t;
}

// Where the camera hangs, at most `back` metres behind the head.
LwPosition camera_at(const LwPosition &head, float yaw, float pitch, float back) {
    const float share = back / behind;
    LwPosition c = head;
    lw_move(&c, -sinf(yaw) * cosf(pitch) * back + cosf(yaw) * aside * share,
            -sinf(pitch) * back + over * share,
            cosf(yaw) * cosf(pitch) * back + sinf(yaw) * aside * share);
    return c;
}

void animate(Player *p, const LwInput *in, const LwServices *s, float dt) {
    p->seen = 1;
    if (lw_bit(in->pressed, LW_KEY_V))
        p->close = !p->close;
    const float flat = sqrtf(p->velocity[0] * p->velocity[0] + p->velocity[2] * p->velocity[2]);
    const float ahead =
        flat > .1f ? (p->velocity[0] * sinf(p->yaw) - p->velocity[2] * cosf(p->yaw)) / flat : 1;
    const bool off = !p->walking || !p->standing;
    if (p->carried)
        p->facing = toward(p->facing, p->yaw, 1 - expf(-dt * 12));
    else if (flat > .4f) {
        // Backing away, it keeps looking ahead and steps backward.
        const float way =
            atan2f(p->velocity[0], -p->velocity[2]) + (ahead < -.3f ? 3.14159265f : 0);
        p->facing = toward(p->facing, way, 1 - expf(-dt * 10));
    }
    p->facing = fmodf(p->facing, 6.2831853f);
    const float pace = off ? 0 : clamp(flat / 4.5f, 0, 2);
    p->pace += (pace - p->pace) * (1 - expf(-dt * 10));
    p->air += ((off ? 1.0f : 0.0f) - p->air) * (1 - expf(-dt * (off ? 6.0f : 14.0f)));
    p->carry += ((p->carried ? 1.0f : 0.0f) - p->carry) * (1 - expf(-dt * 10));
    p->stride += off ? 0 : flat * dt * (flat > 6 ? 1.75f : 2.3f) * (ahead < -.3f ? -1.0f : 1.0f);
    if (p->stride > 6.2831853f)
        p->stride -= 6.2831853f;
    if (p->stride < 0)
        p->stride += 6.2831853f;
    // The camera comes closer rather than go into the land or the water.
    float back = p->close ? 0 : behind;
    for (; back > .3f; back -= .15f) {
        const LwPosition c = camera_at(p->position, p->yaw, p->pitch, back);
        if (lw_height(&c) > surface(s, c) + .25f)
            break;
    }
    p->back += (back - p->back) * (1 - expf(-dt * (back < p->back ? 30.0f : 6.0f)));
}

void step(void *state, const LwInput *inputs, uint32_t players, const LwServices *s, float dt) {
    auto *g = static_cast<State *>(state);
    for (uint32_t i = 0; i < players && i < LW_MAX_PLAYERS; i++) {
        move(&g->players[i], i, &inputs[i], s, dt);
        handle(&g->players[i], &inputs[i], s);
        animate(&g->players[i], &inputs[i], s, dt);
        if (lw_bit(inputs[i].pressed, LW_KEY_T))
            g->passing = !g->passing;
        g->sun += 12 * dt *
                  static_cast<float>(lw_bit(inputs[i].held, LW_KEY_RIGHT_BRACKET) -
                                     lw_bit(inputs[i].held, LW_KEY_LEFT_BRACKET));
    }
    g->seconds = fmodf(g->seconds + dt, 1000);
    if (g->passing)
        g->sun += 1.5f * dt;
    g->sun = g->sun > 190 ? -10 : g->sun < -10 ? 190 : g->sun;
}

void view(const void *before, const void *now, float between, uint32_t player, LwView *out) {
    const auto *a = static_cast<const State *>(before), *b = static_cast<const State *>(now);
    const Player &p = a->players[player], &q = b->players[player];
    float step[3];
    lw_between(&p.position, &q.position, step);
    out->position = p.position;
    lw_move(&out->position, step[0] * between, step[1] * between, step[2] * between);
    out->yaw = lerp(p.yaw, q.yaw, between);
    out->pitch = lerp(p.pitch, q.pitch, between);
    out->sun_elevation = b->sun * 0.01745329252f;
    out->sun_azimuth = 130 * 0.01745329252f;
    const float back = lerp(p.back, q.back, between);
    const LwPosition eyes = out->position;
    if (back > .05f)
        out->position = camera_at(eyes, out->yaw, out->pitch, back);
    for (uint32_t i = 0; i < LW_MAX_PLAYERS; i++) {
        const Player &m = a->players[i], &n = b->players[i];
        if (i != player && !n.seen)
            continue;
        if (i == player && back < .7f)
            continue; // looking out of it
        robot::Pose pose;
        float move[3];
        lw_between(&m.position, &n.position, move);
        pose.feet = m.position;
        lw_move(&pose.feet, move[0] * between, move[1] * between - eye, move[2] * between);
        pose.facing = toward(m.facing, n.facing, between);
        float look = toward(0, lerp(m.yaw, n.yaw, between) - pose.facing, 1);
        pose.head_yaw = clamp(look, -1.1f, 1.1f);
        pose.pitch = lerp(m.pitch, n.pitch, between);
        pose.stride = toward(m.stride, n.stride, between);
        pose.pace = lerp(m.pace, n.pace, between);
        pose.air = lerp(m.air, n.air, between);
        pose.carry = lerp(m.carry, n.carry, between);
        pose.seconds = b->seconds;
        robot::draw(pose, out);
    }
    out->highlight = q.looked_at;
    if (q.carried)
        snprintf(out->label, sizeof out->label,
                 q.too_heavy ? "this %s is too heavy to lift | E let go"
                             : "carrying a %s | E let go | F throw",
                 q.name);
    else if (q.looked_at)
        snprintf(out->label, sizeof out->label, "%s | E pick up", q.name);
    else
        snprintf(out->label, sizeof out->label,
                 "%s | G walk or fly | V view | B stones | [ ] sun | T time",
                 q.walking ? "walking" : "flying");
}

const LwGame game = {LW_GAME_VERSION, sizeof(State), "First Light", start, step, view};

} // namespace

extern "C" LW_EXPORT const LwGame *lw_game(void) { return &game; }
