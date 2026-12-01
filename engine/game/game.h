#pragma once
// The whole contract between the engine and a game, in plain C. A game is a shared library
// that exports lw_game(). It includes this file and nothing else of the engine.
//
// A game's entire state is one block of plain bytes, with no pointers, that the engine owns.
// It changes only in step(), from that state, the inputs and the services, at a fixed rate.
// So it can be copied, saved, compared, replayed, and sent to other machines.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LW_GAME_VERSION 1
#define LW_TICKS_PER_SECOND 60
#define LW_MAX_PLAYERS 64

// Keys are USB HID usage numbers, the same on every platform.
enum {
    LW_KEY_A = 4,
    LW_KEY_D = 7,
    LW_KEY_G = 10,
    LW_KEY_S = 22,
    LW_KEY_T = 23,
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

// What a game may ask of the engine. Answers depend only on the world, never on time,
// frame rate or graphics settings.
typedef struct {
    void *engine;
    float (*ground)(void *engine, float x, float z); // metres
    float (*water)(void *engine, float x, float z);  // below the ground where there is none
} LwServices;

typedef struct {
    float position[3];
    float yaw, pitch;                 // radians; yaw 0 looks toward -z
    float sun_elevation, sun_azimuth; // radians
    char label[64];                   // shown in the window's title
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
