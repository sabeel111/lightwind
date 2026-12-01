#include "core/handle.h"

namespace lw {

bool handles_create(HandlePool *p, Arena *a, uint32_t capacity) {
    *p = {};
    const size_t mark = a->used;
    const size_t bytes = size_t{capacity} * sizeof(uint32_t);
    auto *generation = static_cast<uint32_t *>(arena_push(a, bytes, alignof(uint32_t)));
    auto *free_list = static_cast<uint32_t *>(arena_push(a, bytes, alignof(uint32_t)));
    if (!generation || !free_list) {
        arena_rewind(a, mark);
        return false;
    }
    for (uint32_t i = 0; i < capacity; i++) {
        generation[i] = 0;
        free_list[i] = capacity - 1 - i; // lowest index first
    }
    *p = {generation, free_list, capacity, capacity, 0};
    return true;
}

Handle handles_acquire(HandlePool *p) {
    if (p->free_count == 0)
        return {};
    const uint32_t i = p->free_list[--p->free_count];
    p->generation[i]++;
    p->live++;
    return {i, p->generation[i]};
}

bool handles_valid(const HandlePool *p, Handle h) {
    return h.index < p->capacity && (h.generation & 1) && p->generation[h.index] == h.generation;
}

bool handles_release(HandlePool *p, Handle h) {
    if (!handles_valid(p, h))
        return false;
    p->live--;
    p->generation[h.index]++;
    // A slot whose generation wrapped is retired, or old handles would match again.
    if (p->generation[h.index] != 0)
        p->free_list[p->free_count++] = h.index;
    return true;
}

} // namespace lw
