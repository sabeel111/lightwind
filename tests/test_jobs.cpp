#include "core/jobs.h"
#include "core/platform.h"
#include <cstdio>
#include <initializer_list>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr uint32_t n = 20000;
std::atomic<uint32_t> counts[n];

void clear() {
    for (auto &c : counts)
        c.store(0);
}

bool all(uint32_t many, uint32_t times) {
    for (uint32_t i = 0; i < many; i++)
        if (counts[i].load() != times)
            return false;
    return true;
}

// Every item exactly once, whatever the sizes, and never outside the range.
bool test_for(lw::Jobs *j) {
    for (const uint32_t grain : {0u, 1u, 7u, 1000u, n, n * 2})
        for (const uint32_t count : {0u, 1u, 2u, 63u, n}) {
            clear();
            std::atomic<bool> fine{true};
            lw::jobs_for(j, count, grain, [&](uint32_t a, uint32_t b) {
                if (a >= b || b > count || b - a > (grain ? grain : 1))
                    fine.store(false);
                for (uint32_t i = a; i < b && i < n; i++)
                    counts[i].fetch_add(1);
            });
            REQUIRE(fine.load() && all(count, 1));
        }
    return true;
}

bool test_nested(lw::Jobs *j) {
    clear();
    lw::jobs_for(j, 40, 1, [&](uint32_t a, uint32_t) {
        lw::jobs_for(j, 10, 1, [&](uint32_t b, uint32_t) {
            lw::jobs_for(j, 50, 3, [&](uint32_t c, uint32_t d) {
                for (uint32_t i = c; i < d; i++)
                    counts[a * 500 + b * 50 + i].fetch_add(1);
            });
        });
    });
    REQUIRE(all(n, 1));
    return true;
}

void touch(void *, uint32_t i) { counts[i].fetch_add(1); }

// More jobs than the queue holds, of both kinds.
bool test_single_jobs(lw::Jobs *j) {
    clear();
    lw::JobGroup g[2];
    for (uint32_t i = 0; i < n; i++)
        lw::jobs_add(j, i % 2 ? lw::JobKind::frame : lw::JobKind::background, touch, nullptr, i,
                     &g[i % 2]);
    lw::jobs_wait(j, &g[1]);
    lw::jobs_wait(j, &g[0]);
    REQUIRE(all(n, 1) && lw::jobs_done(g[0]) && lw::jobs_done(g[1]));
    return true;
}

struct Chain {
    lw::Jobs *j;
    lw::JobGroup *g;
};

void grow(void *data, uint32_t i) {
    auto *c = static_cast<Chain *>(data);
    counts[i].fetch_add(1);
    for (uint32_t k = i * 2 + 1; k <= i * 2 + 2; k++)
        if (k < 5000)
            lw::jobs_add(c->j, lw::JobKind::frame, grow, c, k, c->g);
}

// Jobs that add jobs to the group being waited for.
bool test_jobs_that_add(lw::Jobs *j) {
    clear();
    lw::JobGroup g;
    Chain c{j, &g};
    lw::jobs_add(j, lw::JobKind::frame, grow, &c, 0, &g);
    lw::jobs_wait(j, &g);
    REQUIRE(all(5000, 1));
    return true;
}

std::atomic<uint32_t> now_background, most_background;
std::atomic<bool> hold;

void slow(void *, uint32_t) {
    const uint32_t now = now_background.fetch_add(1) + 1;
    uint32_t most = most_background.load();
    while (now > most && !most_background.compare_exchange_weak(most, now)) {
    }
    while (hold.load())
        std::this_thread::yield();
    now_background.fetch_sub(1);
}

// However much is loading, frame work still gets done.
bool test_background_never_starves(lw::Jobs *j) {
    if (j->worker_count < 2)
        return true;
    hold.store(true);
    most_background.store(0);
    lw::JobGroup background;
    for (uint32_t i = 0; i < 100; i++)
        lw::jobs_add(j, lw::JobKind::background, slow, nullptr, i, &background);
    clear();
    lw::JobGroup frame;
    for (uint32_t i = 0; i < 1000; i++)
        lw::jobs_add(j, lw::JobKind::frame, touch, nullptr, i, &frame);
    // Not waited for with jobs_wait, which would do the work itself.
    const uint64_t deadline = lw::os_now_ns() + 10'000'000'000u;
    while (!lw::jobs_done(frame) && lw::os_now_ns() < deadline)
        std::this_thread::yield();
    const bool finished = lw::jobs_done(frame);
    hold.store(false);
    lw::jobs_wait(j, &background);
    REQUIRE(finished && all(1000, 1));
    REQUIRE(most_background.load() >= 1 && most_background.load() <= j->background_limit);
    return true;
}

// Workers that went to sleep must wake, every time.
bool test_waking(lw::Jobs *j) {
    for (uint32_t i = 0; i < 200; i++) {
        lw::JobGroup g;
        counts[0].store(0);
        lw::os_sleep_until_ns(lw::os_now_ns() + 200'000);
        lw::jobs_add(j, i % 2 ? lw::JobKind::frame : lw::JobKind::background, touch, nullptr, 0,
                     &g);
        const uint64_t deadline = lw::os_now_ns() + 5'000'000'000u;
        while (!lw::jobs_done(g) && lw::os_now_ns() < deadline)
            std::this_thread::yield();
        REQUIRE(lw::jobs_done(g) && counts[0].load() == 1);
    }
    return true;
}

} // namespace

int main() {
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
    constexpr int rounds = 1; // it is many times slower
#else
    constexpr int rounds = 5;
#endif
#else
    constexpr int rounds = 5;
#endif
    for (const uint32_t threads : {1u, 2u, 3u, 0u, 64u, 1000u}) {
        lw::Budget ram;
        ram.limit = 16 << 20;
        lw::Arena a;
        lw::arena_create(&a, &ram, "jobs", 16 << 20);
        lw::Jobs j;
        if (!lw::jobs_create(&j, &a, threads) || (threads == 1 && j.worker_count != 0))
            return 1;
        bool ok = true;
        for (int round = 0; round < rounds && ok; round++)
            ok = test_for(&j) && test_nested(&j) && test_single_jobs(&j) &&
                 test_jobs_that_add(&j) && test_background_never_starves(&j);
        ok = ok && test_waking(&j);
        lw::jobs_destroy(&j);
        lw::arena_destroy(&a);
        if (!ok) {
            std::fprintf(stderr, "with %u threads\n", threads);
            return 1;
        }
    }
    // Not having any is allowed.
    return test_for(nullptr) ? 0 : 1;
}
