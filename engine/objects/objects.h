#pragma once
#include "core/memory.h"
#include "core/position.h"
#include "world/world.h"

namespace lw {

enum class Shape : uint32_t { rock, box, log, bush };
constexpr uint32_t shape_count = 4, max_kinds = 64;

// One kind of object, from a game's objects.txt. Ramps rise from a to b, or fall when a > b.
struct Kind {
    char name[32] = {};
    Shape shape = Shape::rock;
    float size[3] = {1, 1, 1}; // metres, before scaling
    float mass = 1;            // kilograms, before scaling
    float color[2][3] = {{.5f, .5f, .5f}, {.5f, .5f, .5f}};
    float per_hectare = 0; // how many the land offers; the rules thin them
    float wet[2] = {-2, -1}, height[2] = {-2e9f, -1e9f}, slope[2] = {-2, -1};
    float scale[2] = {1, 1};
    float sink = 0; // how much of its height is in the ground
    float radius = 1;
};

struct Kinds {
    Kind kinds[max_kinds];
    uint32_t count = 0;
};

bool kinds_load(Kinds *k, const char *path); // a game without the file has no objects

constexpr uint32_t block_objects = 32, no_block = UINT32_MAX;

// Thirty-two objects of one cell, one array for each property. Mirrors Block in
// shaders/objects.slang. A column of the world: y is the height, x and z are within the cell.
struct Block {
    float x[block_objects], y[block_objects], z[block_objects], radius[block_objects];
    uint32_t rotation[block_objects];
    uint32_t kind_scale[block_objects]; // kind in the low half, scale * 4096 in the high half
    uint32_t alive, spare;
    int32_t cell[2]; // x, z
    uint32_t next, first_slot;
    float low, high; // the heights its objects span
};

// An object that was touched. These records are all that is saved, compared or sent.
struct Loose {
    uint64_t id;
    Position position;
    uint32_t rotation, kind_scale;
    uint32_t removed, unused;
};

struct Cell {
    int32_t x, z;
    uint32_t first, next; // its blocks; the next cell in the same bucket
    bool used, recent;
};

struct Objects {
    const World *world = nullptr;
    const Kinds *kinds = nullptr;
    uint32_t seed = 0;
    float widest = 0;

    // A cache. Nothing here may influence a result.
    Block *blocks = nullptr;
    uint32_t *free_blocks = nullptr, *buckets = nullptr;
    Cell *cells = nullptr;
    uint32_t *version = nullptr; // of each block, so that a copy knows when it is stale
    uint32_t block_count = 0, free_count = 0, cell_count = 0, bucket_mask = 0, hand = 0, loaded = 0;

    // The truth.
    Loose *loose = nullptr;
    uint32_t loose_count = 0, loose_capacity = 0;
    uint64_t made = 0;

    // Finds loose objects by the cell they came from, and by the cell they are in.
    uint32_t *home_head = nullptr, *home_next = nullptr, *here_head = nullptr, *here_next = nullptr;
    uint32_t loose_mask = 0;
};

bool objects_create(Objects *o, Arena *a, const World *w, const Kinds *k, uint32_t seed,
                    uint32_t max_blocks, uint32_t max_loose);

// The first block of a cell, loading it if needed. Pointers into blocks stay good only until
// another cell is loaded.
uint32_t objects_cell(Objects *o, int32_t x, int32_t z);
bool objects_cell_loaded(const Objects *o, int32_t x, int32_t z);

struct Found {
    uint64_t id = 0; // 0 is nothing
    float distance = 0;
};

// The first object along a ray that passes within `radius` of its surface.
Found objects_ray(Objects *o, const Position &from, const float direction[3], float reach,
                  float radius);
// Every object whose surface is within `radius`. Returns how many there were, even beyond `max`.
uint32_t objects_near(Objects *o, const Position &at, float radius, uint64_t *ids, uint32_t max);

bool objects_get(Objects *o, uint64_t id, LwObject *out);
bool objects_move(Objects *o, uint64_t id, const Position &to, const float rotation[4]);
bool objects_remove(Objects *o, uint64_t id);
uint64_t objects_make(Objects *o, uint32_t kind, const Position &at, const float rotation[4],
                      float scale);

// Forgets all changes, or replaces them with the given ones.
bool objects_restore(Objects *o, const Loose *loose, uint32_t count, uint64_t made);

// Which block and slot an untouched object is in, for drawing. False if it is loose or not loaded.
bool objects_slot(const Objects *o, uint64_t id, uint32_t *block, uint32_t *slot);

uint32_t rotation_pack(const float q[4]);
void rotation_unpack(uint32_t packed, float q[4]);

} // namespace lw
