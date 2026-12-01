#pragma once
#include "content/scene.h"
#include "core/memory.h"
#include "world/world.h"

namespace lw {

// What a game gives the engine. Plugins read it; the engine itself does not look inside.
struct Content {
    Recipe recipe;
    Materials materials;
    World world;
};

// Each says what is wrong, and on which line.
bool recipe_load(Recipe *r, const char *path);
bool materials_load(Materials *m, const char *path);

// Reads a game directory. The world comes from the cache when the same recipe and seed
// were generated before.
bool content_load(Content *c, Arena *a, const char *game_directory, uint32_t seed,
                  const char *cache_directory);

} // namespace lw
