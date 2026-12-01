#pragma once
#include "core/memory.h"

namespace lw {

// Names a slot instead of an address. Stays safe to hold after the slot is freed:
// the generation no longer matches. A zero handle is never valid.
struct Handle {
    uint32_t index = 0;
    uint32_t generation = 0;
};

// Hands out slot indices. The caller keeps its data in arrays of `capacity` elements.
struct HandlePool {
    uint32_t *generation = nullptr; // odd while the slot is live
    uint32_t *free_list = nullptr;
    uint32_t free_count = 0;
    uint32_t capacity = 0;
    uint32_t live = 0;
};

bool handles_create(HandlePool *p, Arena *a, uint32_t capacity);
Handle handles_acquire(HandlePool *p); // a zero handle when full
bool handles_valid(const HandlePool *p, Handle h);
bool handles_release(HandlePool *p, Handle h); // false if stale

} // namespace lw
