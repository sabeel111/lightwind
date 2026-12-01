#pragma once
// A robot made of simple parts, posed by arithmetic. It is only a picture: the body that walks
// and collides is the engine's.
#include "game/game.h"
#include <initializer_list>
#include <math.h>

namespace robot {

struct Vec {
    float x, y, z;
};
struct Quat {
    float x, y, z, w;
};

inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

inline Vec turn(Quat q, Vec v) {
    const Vec t = {2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z),
                   2 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
            v.z + q.w * t.z + q.x * t.y - q.y * t.x};
}

inline Quat about_x(float a) { return {sinf(a / 2), 0, 0, cosf(a / 2)}; }
inline Quat about_y(float a) { return {0, sinf(a / 2), 0, cosf(a / 2)}; }
inline Quat about_z(float a) { return {0, 0, sinf(a / 2), cosf(a / 2)}; }

struct Pose {
    LwPosition feet;
    float facing;          // yaw: 0 looks toward -z
    float head_yaw, pitch; // of the head, from the body
    float stride;          // where in its walk it is, in radians
    float pace;            // 0 standing, 1 walking, 2 running
    float air;             // 0 on the ground, 1 off it
    float carry;           // 0 to 1: arms held out
    float seconds;
};

struct Builder {
    LwView *out;
    LwPosition feet;
    Quat body;

    // A part at `at`, measured from between the feet, before the body is turned.
    void add(uint32_t shape, Vec at, Quat q, Vec size, Vec color, float glow = 0) {
        if (out->part_count == LW_MAX_PARTS)
            return;
        LwPart &p = out->parts[out->part_count++];
        const Vec w = turn(body, at);
        const Quat r = body * q;
        p = {
            feet, {r.x, r.y, r.z, r.w}, {size.x, size.y, size.z}, {color.x, color.y, color.z}, glow,
            shape};
        lw_move(&p.position, w.x, w.y, w.z);
    }

    // A limb of two pieces. Angles swing it forward; returns where it ends.
    Vec limb(Vec root, float upper, float lower, float first, float second, float spread,
             float thick, Vec color, Vec joint) {
        const Quat a = about_z(spread) * about_x(first), b = a * about_x(second);
        const Vec elbow = root + turn(a, {0, -upper, 0}), end = elbow + turn(b, {0, -lower, 0});
        const Vec half_a = root + turn(a, {0, -upper / 2, 0}),
                  half_b = elbow + turn(b, {0, -lower / 2, 0});
        add(LW_PART_BALL, root, a, {thick * 1.35f, thick * 1.35f, thick * 1.35f}, joint);
        add(LW_PART_BOX, half_a, a, {thick, upper * .86f, thick}, color);
        add(LW_PART_BALL, elbow, a, {thick * 1.15f, thick * 1.15f, thick * 1.15f}, joint);
        add(LW_PART_BOX, half_b, b, {thick * .85f, lower * .88f, thick * .85f}, color);
        return end;
    }
};

inline float mix(float a, float b, float t) { return a + (b - a) * t; }

inline void draw(const Pose &p, LwView *out) {
    const Vec shell = {.27f, .285f, .30f}, accent = {.46f, .115f, .012f},
              dark = {.035f, .038f, .045f}, light = {.15f, .75f, 1.0f};
    const float swing = sinf(p.stride), ground = 1 - p.air, pace = fminf(p.pace, 2);
    // It rises a little as the legs pass each other, and leans into its speed.
    const float bob = ground * pace * .022f * cosf(p.stride * 2) + .006f * sinf(p.seconds * 1.7f);
    const float crouch = ground * pace * .02f;
    Builder b{out, p.feet, about_y(-p.facing)};
    const float hip = .86f + bob - crouch;
    const Quat lean =
        about_x(-.055f * pace * ground - .10f * p.air) * about_y(swing * .10f * pace * ground);

    for (const float side : {-1.0f, 1.0f}) {
        const float s = swing * side, lift = cosf(p.stride) * side;
        // Positive swings a leg forward, toward -z.
        float thigh = s * .42f * pace * ground,
              knee = -(.10f + fmaxf(lift, 0) * .62f * pace) * ground;
        thigh = mix(thigh, side > 0 ? .62f : .22f, p.air);
        knee = mix(knee, side > 0 ? -1.05f : -.75f, p.air);
        const Vec ankle =
            b.limb({side * .13f, hip, 0}, .42f, .40f, thigh, knee, side * .03f, .13f, shell, dark);
        const Quat flat = about_x(p.air * -.45f + fminf(thigh + knee, 0) * .25f * ground);
        b.add(LW_PART_BOX, ankle + Vec{0, -.005f, -.045f}, flat, {.14f, .075f, .29f}, dark);
        b.add(LW_PART_BOX, ankle + turn(flat, {0, .035f, -.10f}), flat, {.12f, .05f, .14f}, accent);

        const Vec shoulder = Vec{0, hip + .10f, 0} + turn(lean, {side * .285f, .43f, 0});
        float upper = -s * .40f * pace * ground, lower = (.22f + .28f * pace) * ground;
        upper = mix(upper, .35f, p.air);
        upper = mix(upper, 1.05f - p.pitch * .6f, p.carry);
        lower = mix(lower, .42f, p.carry);
        const float spread = side * mix(mix(.10f, .55f, p.air), -.12f, p.carry);
        const Vec hand = b.limb(shoulder, .29f, .27f, upper, lower, spread, .10f, shell, dark);
        b.add(LW_PART_BOX, hand, about_x(upper + lower), {.10f, .11f, .12f}, dark);
        b.add(LW_PART_BOX, shoulder + turn(lean, {side * .02f, .05f, 0}), lean, {.17f, .10f, .22f},
              accent);
    }

    const Vec waist = {0, hip + .02f, 0};
    auto on_body = [&](Vec v) { return Vec{0, hip + .10f, 0} + turn(lean, v); };
    b.add(LW_PART_BOX, waist, about_y(-swing * .08f * pace * ground), {.34f, .16f, .22f}, dark);
    b.add(LW_PART_BOX, on_body({0, .10f, 0}), lean, {.24f, .16f, .18f}, dark);
    b.add(LW_PART_BOX, on_body({0, .32f, 0}), lean, {.46f, .36f, .28f}, shell);
    b.add(LW_PART_BOX, on_body({0, .37f, -.145f}), lean, {.30f, .18f, .03f}, dark);
    b.add(LW_PART_BALL, on_body({0, .37f, -.155f}), lean, {.10f, .10f, .05f}, light,
          .22f + .06f * sinf(p.seconds * 2.6f));
    b.add(LW_PART_BOX, on_body({0, .34f, .19f}), lean, {.32f, .34f, .13f}, accent); // the pack
    for (const float side : {-1.0f, 1.0f})
        b.add(LW_PART_BOX, on_body({side * .09f, .16f, .20f}), lean, {.09f, .08f, .09f}, dark, 0);
    b.add(LW_PART_BOX, on_body({0, .53f, 0}), lean, {.12f, .09f, .12f}, dark); // the neck

    const Quat head = lean * about_y(-p.head_yaw) * about_x(p.pitch * .7f);
    const Vec skull = on_body({0, .70f, -.01f});
    b.add(LW_PART_BOX, skull, head, {.27f, .24f, .28f}, shell);
    b.add(LW_PART_BOX, skull + turn(head, {0, .015f, -.135f}), head, {.23f, .11f, .03f}, dark);
    for (const float side : {-1.0f, 1.0f}) {
        b.add(LW_PART_BALL, skull + turn(head, {side * .055f, .015f, -.15f}), head,
              {.055f, .055f, .03f}, light, .35f);
        b.add(LW_PART_BOX, skull + turn(head, {side * .15f, 0, .01f}), head, {.035f, .11f, .11f},
              accent);
    }
    b.add(LW_PART_BOX, skull + turn(head, {.10f, .19f, .06f}), head, {.014f, .17f, .014f}, dark);
    b.add(LW_PART_BALL, skull + turn(head, {.10f, .285f, .06f}), head, {.04f, .04f, .04f},
          {1, .25f, .05f}, .25f + .2f * sinf(p.seconds * 4));
}

} // namespace robot
