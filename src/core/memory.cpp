#include "core/memory.h"
#include "core/platform.h"
#include <cassert>
#include <cstring>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define LW_ASAN 1
#endif
#endif
#if defined(LW_ASAN) || defined(__SANITIZE_ADDRESS__)
#include <sanitizer/asan_interface.h>
#define LW_POISON(p, n) __asan_poison_memory_region(p, n)
#define LW_UNPOISON(p, n) __asan_unpoison_memory_region(p, n)
#else
#define LW_POISON(p, n) ((void)(p), (void)(n))
#define LW_UNPOISON(p, n) ((void)(p), (void)(n))
#endif

namespace lw {
namespace {

constexpr size_t commit_step = size_t{64} * 1024;

bool charge(Budget *b, uint64_t bytes) {
    uint64_t used = b->used.load(std::memory_order_relaxed);
    do {
        if (used > b->limit || bytes > b->limit - used)
            return false;
    } while (!b->used.compare_exchange_weak(used, used + bytes, std::memory_order_relaxed));
    return true;
}

} // namespace

bool arena_create(Arena *a, Budget *budget, const char *name, size_t reserve) {
    *a = {};
    if (reserve == 0 || reserve > SIZE_MAX - commit_step)
        return false;
    reserve = (reserve + commit_step - 1) / commit_step * commit_step;
    void *p = os_reserve(reserve);
    if (!p)
        return false;
    a->budget = budget;
    a->base = static_cast<unsigned char *>(p);
    a->reserved = reserve;
    a->name = name;
    return true;
}

void *arena_push(Arena *a, size_t bytes, size_t align) {
    assert(align && (align & (align - 1)) == 0 && align <= os_page_size());
    if (align < 8)
        align = 8; // the sanitizer's granularity
    const size_t start = (a->used + align - 1) & ~(align - 1);
    if (start > a->reserved || bytes > a->reserved - start)
        return nullptr;
    const size_t end = start + bytes;
    if (end > a->committed) {
        const size_t target = (end + commit_step - 1) / commit_step * commit_step;
        const size_t grow = target - a->committed;
        if (!charge(a->budget, grow))
            return nullptr;
        if (!os_commit(a->base + a->committed, grow)) {
            a->budget->used.fetch_sub(grow, std::memory_order_relaxed);
            return nullptr;
        }
        LW_POISON(a->base + a->committed, grow);
        a->committed = target;
    }
    LW_UNPOISON(a->base + start, bytes);
    a->used = end;
    if (end > a->peak)
        a->peak = end;
    return a->base + start;
}

void arena_rewind(Arena *a, size_t used) {
    assert(used <= a->used);
    // Alignment gaps are poisoned already, so clear the range before writing to it.
    LW_UNPOISON(a->base + used, a->used - used);
#ifndef NDEBUG
    if (a->used > used)
        std::memset(a->base + used, 0xDD, a->used - used);
#endif
    LW_POISON(a->base + used, a->used - used);
    a->used = used;
}

void arena_destroy(Arena *a) {
    if (!a->base)
        return;
    LW_UNPOISON(a->base, a->committed);
    os_release(a->base, a->reserved);
    a->budget->used.fetch_sub(a->committed, std::memory_order_relaxed);
    *a = {};
}

} // namespace lw
