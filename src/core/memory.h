#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace lw {

// A hard cap shared by arenas. Any thread may charge it.
struct Budget {
    std::atomic<uint64_t> used{0};
    uint64_t limit = 0;
};

// Memory that is freed together. Reserves address space up front and commits as it
// grows, so pointers stay valid until reset or rewind. Owned by one thread.
struct Arena {
    Budget *budget = nullptr;
    unsigned char *base = nullptr;
    size_t used = 0;
    size_t committed = 0;
    size_t reserved = 0;
    size_t peak = 0;
    const char *name = nullptr;
};

bool arena_create(Arena *a, Budget *budget, const char *name, size_t reserve);

// Uninitialized memory, or null when the arena or its budget is full.
// align must be a power of two no larger than a page.
void *arena_push(Arena *a, size_t bytes, size_t align);

// Frees everything pushed after `used` had this value. Freed memory is poisoned in
// debug builds, and any later use is an error under AddressSanitizer.
void arena_rewind(Arena *a, size_t used);

// Returns all memory, and what it charged, to the system and the budget.
void arena_destroy(Arena *a);

} // namespace lw
