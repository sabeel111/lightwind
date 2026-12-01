#pragma once
// The whole contract between the engine and a game, in plain C. A game is a shared library
// that exports lw_game(). It includes this file and nothing else of the engine.
//
// A game's entire state is one block of plain bytes, with no pointers, that the engine owns.
// It changes only in step(), from that state, the inputs and the services, at a fixed rate.
// So it can be copied, saved, compared, replayed, and sent to other machines.
#include <math.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LW_GAME_VERSION 5
#define LW_MAX_PARTS 256
#define LW_CELL_SIZE 64.0f
#define LW_TICKS_PER_SECOND 60
#define LW_MAX_PLAYERS 64

// Keys are USB HID usage numbers, the same on every platform.
enum {
    LW_KEY_A = 4,
    LW_KEY_B = 5,
    LW_KEY_D = 7,
    LW_KEY_E = 8,
    LW_KEY_F = 9,
    LW_KEY_G = 10,
    LW_KEY_S = 22,
    LW_KEY_T = 23,
    LW_KEY_V = 25,
    LW_KEY_W = 26,
    LW_KEY_SPACE = 44,
    LW_KEY_LEFT_BRACKET = 47,
    LW_KEY_RIGHT_BRACKET = 48,
    LW_KEY_LEFT_CTRL = 224,
    LW_KEY_LEFT_SHIFT = 225
};

// One player's input for one tick.
typedef struct {
    uint32_t held[8];    // a bit for each key that is down
    uint32_t pressed[8]; // a bit for each key that went down since the last tick
    float look[2];       // mouse movement since the last tick, in pixels
    float wheel;
    float unused;
} LwInput;

static inline int lw_bit(const uint32_t *bits, int key) {
    return (int)(bits[key >> 5] >> (key & 31) & 1u);
}

// A place: a cell, and metres within it from 0 up to LW_CELL_SIZE. It has the same precision
// everywhere. Do not add to `local` directly: lw_move keeps it in range.
typedef struct {
    int32_t cell[3];
    float local[3];
} LwPosition;

static inline void lw_move(LwPosition *p, float x, float y, float z) {
    const float by[3] = {x, y, z};
    for (int i = 0; i < 3; i++) {
        float v = p->local[i] + by[i];
        if (v < 0 || v >= LW_CELL_SIZE) {
            float cells = floorf(v / LW_CELL_SIZE);
            v -= cells * LW_CELL_SIZE;
            p->cell[i] += (int32_t)cells;
            if (v >= LW_CELL_SIZE) { // a tiny negative number rounds up to a whole cell
                v = 0;
                p->cell[i] += 1;
            }
        }
        p->local[i] = v;
    }
}

static inline void lw_between(const LwPosition *a, const LwPosition *b, float out[3]) {
    for (int i = 0; i < 3; i++)
        out[i] = (float)(b->cell[i] - a->cell[i]) * LW_CELL_SIZE + (b->local[i] - a->local[i]);
}

// Sets how high a place is, in metres.
static inline void lw_set_height(LwPosition *p, float y) {
    p->cell[1] = 0;
    p->local[1] = 0;
    lw_move(p, 0, y, 0);
}

static inline float lw_height(const LwPosition *p) {
    return (float)p->cell[1] * LW_CELL_SIZE + p->local[1];
}

typedef struct {
    uint64_t id;
    LwPosition position; // of its middle
    float rotation[4];   // a quaternion: x, y, z, w
    float scale, radius, height, mass;
    uint32_t kind;
    const char *name;
} LwObject;

// What a game may ask of the engine. Answers depend only on the world, never on time,
// frame rate or graphics settings.
typedef struct {
    void *engine;
    LwPosition centre;                                   // of the world, at height 0
    float (*ground)(void *engine, const LwPosition *at); // height in metres
    float (*water)(void *engine, const LwPosition *at);  // below the ground where there is none

    // Objects. Almost everything in the world is one, and each can be found, moved and
    // removed. Their changes belong to the simulation, as the game's own state does.
    uint64_t (*look)(void *engine, const LwPosition *from, const float direction[3], float reach,
                     float radius);
    uint32_t (*near_to)(void *engine, const LwPosition *at, float radius, uint64_t *ids,
                        uint32_t max);
    int (*get)(void *engine, uint64_t id, LwObject *out);
    int (*move)(void *engine, uint64_t id, const LwPosition *to,
                const float rotation[4]); // null keeps it
    int (*remove)(void *engine, uint64_t id);
    uint64_t (*make)(void *engine, uint32_t kind, const LwPosition *at, const float rotation[4],
                     float scale);

    // Physics. Nothing is simulated except near the places a game attends to in each step.
    void (*attend)(void *engine, const LwPosition *at);
    // Walks a person: 1.8 m tall and 0.3 m in radius, with feet at `feet`. `velocity` is kept by
    // the game between steps. `want` is where to go, in metres a second; `jump` is the speed to
    // leave the ground with, or 0. Returns 1 while standing on something.
    int (*walk)(void *engine, uint32_t player, LwPosition *feet, float velocity[3],
                const float want[2], float jump, float dt);
    // Pulls an object to a place with at most `strength` newtons. Call it in every step while
    // it is held. Returns 0 if there is no such object.
    int (*hold)(void *engine, uint64_t id, const LwPosition *to, float strength);
    int (*push)(void *engine, uint64_t id, const float impulse[3]); // newton seconds
    int (*speed)(void *engine, uint64_t id, float velocity[3]);     // 0 if it is not moving
} LwServices;

// A simple shape that a game draws itself with: a body, a tool, a marker. It exists only in the
// picture, and nothing collides with it.
enum { LW_PART_ROCK, LW_PART_BOX, LW_PART_TUBE, LW_PART_BALL }; // a tube lies along x
typedef struct {
    LwPosition position; // of its middle
    float rotation[4];   // a quaternion: x, y, z, w
    float size[3];       // metres
    float color[3];      // linear
    float glow;          // light of its own, times its color
    uint32_t shape;
} LwPart;

typedef struct {
    LwPosition position;
    float yaw, pitch;                 // radians; yaw 0 looks toward -z
    float sun_elevation, sun_azimuth; // radians
    uint64_t highlight;               // an object to light up, or 0
    uint32_t part_count, unused;
    LwPart parts[LW_MAX_PARTS];
    char label[96]; // shown in the window's title
} LwView;

typedef struct {
    uint32_t version; // LW_GAME_VERSION
    uint32_t state_bytes;
    const char *name;
    void (*start)(void *state, const LwServices *s); // the state begins as zeros
    void (*step)(void *state, const LwInput *inputs, uint32_t players, const LwServices *s,
                 float dt);
    // What one player sees, `between` (0 to 1) two ticks. Must not change either state.
    void (*view)(const void *before, const void *now, float between, uint32_t player, LwView *out);
} LwGame;

#ifdef _WIN32
#define LW_EXPORT __declspec(dllexport)
#else
#define LW_EXPORT __attribute__((visibility("default")))
#endif

typedef const LwGame *(*LwGetGame)(void);

#ifdef __cplusplus
}
#endif
