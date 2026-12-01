#include "core/handle.h"
#include "core/position.h"
#include "core/safety.h"
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr size_t kib = 1024;

// A hung main thread must still be ended, with the documented exit code.
bool test_watchdog_ends_a_hang() {
    const pid_t child = fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        std::freopen("/dev/null", "w", stderr);
        lw::Limits l;
        l.timeout_s = 1;
        lw::watchdog_start(l);
        for (;;)
            pause();
    }
    const uint64_t deadline = lw::os_now_ns() + 10'000'000'000u;
    int status = 0;
    pid_t done = 0;
    while (done == 0 && lw::os_now_ns() < deadline) {
        done = waitpid(child, &status, WNOHANG);
        usleep(10'000);
    }
    if (done == 0) {
        kill(child, SIGKILL);
        waitpid(child, &status, 0);
    }
    REQUIRE(done == child);
    REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == lw::watchdog_exit_code);
    return true;
}

bool test_watchdog_asks_first() {
    lw::Limits l;
    l.ram = 1;
    lw::Watchdog *w = lw::watchdog_start(l);
    const uint64_t deadline = lw::os_now_ns() + 1'500'000'000u;
    while (lw::watchdog_stop(w) == lw::Stop::none && lw::os_now_ns() < deadline)
        usleep(1000);
    const lw::Stop s = lw::watchdog_stop(w);
    lw::watchdog_end(w);
    REQUIRE(s == lw::Stop::ram);
    return true;
}

bool test_limits() {
    const lw::Limits l = lw::limits_for(8000, 4000);
    REQUIRE(l.ram == 4000 && l.vram == 3000);
    REQUIRE(l.fps && l.timeout_s && l.cpu_celsius && l.gpu_celsius);
    lw::Sample s;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::none); // unknown sensors do not stop a run
    s.ram = l.ram;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::none);
    s.ram = l.ram + 1;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::ram);
    s = {};
    s.elapsed_ns = uint64_t{l.timeout_s} * 1'000'000'000u;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::timeout);
    s = {};
    s.temperature.cpu = l.cpu_celsius;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::cpu_hot);
    s = {};
    s.temperature.gpu = l.gpu_celsius;
    REQUIRE(lw::limits_check(l, s) == lw::Stop::gpu_hot);
    REQUIRE(lw::limits_check(lw::Limits{}, s) == lw::Stop::none);
    return true;
}

bool test_frame_pacing() {
    lw::FramePacer p;
    const uint64_t start = lw::os_now_ns();
    for (int i = 0; i < 11; i++)
        lw::frame_pace(&p, 100);
    REQUIRE(lw::os_now_ns() - start >= 100'000'000u);
    return true;
}

bool test_machine() {
    REQUIRE(lw::os_logical_cpus() > 0);
    REQUIRE(lw::os_ram_total() > lw::os_ram_available() && lw::os_ram_available() > 0);
    REQUIRE(lw::os_ram_resident() > 0);
    const lw::Temperatures t = lw::os_temperatures();
    REQUIRE(t.cpu == lw::temperature_unknown || (t.cpu > 0 && t.cpu < 150));
    REQUIRE(t.gpu == lw::temperature_unknown || (t.gpu > 0 && t.gpu < 150));
    return true;
}

bool test_arena() {
    lw::Budget b;
    b.limit = 256 * kib;
    lw::Arena a;
    REQUIRE(lw::arena_create(&a, &b, "test", 1024 * kib));
    REQUIRE(b.used.load() == 0); // reserving is free
    auto *first = static_cast<unsigned char *>(lw::arena_push(&a, 3, 1));
    auto *second = static_cast<unsigned char *>(lw::arena_push(&a, 100, 256));
    REQUIRE(first && second);
    REQUIRE(reinterpret_cast<uintptr_t>(second) % 256 == 0);
    REQUIRE(second >= first + 3);
    std::memset(first, 1, 3);
    std::memset(second, 2, 100);
    REQUIRE(first[2] == 1);
    REQUIRE(b.used.load() == 64 * kib);

    const size_t mark = a.used;
    REQUIRE(lw::arena_push(&a, 150 * kib, 16));
    REQUIRE(b.used.load() <= b.limit);
    const uint64_t charged = b.used.load();
    REQUIRE(!lw::arena_push(&a, 200 * kib, 16)); // over budget
    REQUIRE(!lw::arena_push(&a, SIZE_MAX - 8, 16));
    REQUIRE(!lw::arena_push(&a, 2048 * kib, 16)); // over the reservation
    REQUIRE(b.used.load() == charged);            // a failure charges nothing
    lw::arena_rewind(&a, mark);
    REQUIRE(a.used == mark && second[99] == 2);
    REQUIRE(a.peak >= 150 * kib);
    lw::arena_destroy(&a);
    REQUIRE(b.used.load() == 0);
    return true;
}

// The cap must hold when arenas on different threads compete for it.
bool test_budget_is_shared() {
    lw::Budget b;
    b.limit = 1024 * kib;
    constexpr int count = 4;
    lw::Arena arenas[count];
    size_t got[count] = {};
    std::thread threads[count];
    for (int i = 0; i < count; i++)
        REQUIRE(lw::arena_create(&arenas[i], &b, "thread", 1024 * kib));
    for (int i = 0; i < count; i++)
        threads[i] = std::thread([&, i] {
            while (lw::arena_push(&arenas[i], 64 * kib, 16))
                got[i]++;
        });
    size_t total = 0;
    for (int i = 0; i < count; i++) {
        threads[i].join();
        total += got[i];
    }
    REQUIRE(total == 16);
    REQUIRE(b.used.load() == b.limit);
    for (lw::Arena &a : arenas)
        lw::arena_destroy(&a);
    REQUIRE(b.used.load() == 0);
    return true;
}

bool test_handles() {
    lw::Budget b;
    b.limit = 1024 * kib;
    lw::Arena a;
    REQUIRE(lw::arena_create(&a, &b, "handles", 1024 * kib));
    lw::HandlePool p;
    REQUIRE(lw::handles_create(&p, &a, 2));
    REQUIRE(!lw::handles_valid(&p, lw::Handle{}));
    const lw::Handle x = lw::handles_acquire(&p);
    const lw::Handle y = lw::handles_acquire(&p);
    REQUIRE(lw::handles_valid(&p, x) && lw::handles_valid(&p, y) && x.index != y.index);
    REQUIRE(!lw::handles_valid(&p, lw::handles_acquire(&p))); // full
    REQUIRE(lw::handles_release(&p, x));
    REQUIRE(!lw::handles_valid(&p, x));
    REQUIRE(!lw::handles_release(&p, x)); // double release
    const lw::Handle z = lw::handles_acquire(&p);
    REQUIRE(z.index == x.index && lw::handles_valid(&p, z));
    REQUIRE(!lw::handles_valid(&p, x)); // stale, though its slot is live again
    REQUIRE(!lw::handles_valid(&p, lw::Handle{99, 1}));
    REQUIRE(p.live == 2);

    p.generation[z.index] = UINT32_MAX; // the last usable generation
    REQUIRE(lw::handles_release(&p, lw::Handle{z.index, UINT32_MAX}));
    REQUIRE(!lw::handles_valid(&p, lw::handles_acquire(&p))); // retired, not reused

    const size_t mark = a.used;
    REQUIRE(!lw::handles_create(&p, &a, 1u << 30));
    REQUIRE(a.used == mark);
    lw::arena_destroy(&a);
    return true;
}

// A long walk must come out the same wherever it starts.
bool test_positions_far_away() {
    const int32_t starts[4] = {0, 1600, -1600, 20'000'000}; // in cells: 0, 102 km, and 1,280,000 km
    lw::Position p[4] = {};
    for (int k = 0; k < 4; k++)
        p[k].cell[0] = p[k].cell[2] = starts[k];
    uint32_t h = 1;
    for (int step = 0; step < 100'000; step++) {
        h = h * 1664525u + 1013904223u;
        const float x = (static_cast<float>(h >> 24) - 127.5f) * .003f,
                    z = (static_cast<float>(h >> 16 & 255) - 120) * .003f;
        for (lw::Position &q : p)
            lw_move(&q, x, z * .1f, z);
    }
    for (int k = 1; k < 4; k++)
        for (int i = 0; i < 3; i++) {
            REQUIRE(p[k].local[i] == p[0].local[i]); // exactly
            REQUIRE(p[k].cell[i] - (i == 1 ? 0 : starts[k]) == p[0].cell[i]);
        }
    return true;
}

bool test_positions() {
    for (const float v : {-1e-9f, -1e-4f, 0.0f, 63.99999f, 64.0f, -64.0f, 1e6f, -1e6f, 4095.5f}) {
        lw::Position q = {};
        lw_move(&q, v, v, v);
        for (int i = 0; i < 3; i++)
            REQUIRE(q.local[i] >= 0 && q.local[i] < lw::cell_size);
        float back[3];
        const lw::Position zero = {};
        lw::position_between(zero, q, back);
        REQUIRE(std::fabs(back[0] - v) <= std::fabs(v) * 1e-6f + 1e-5f);
    }
    const lw::Position far = lw::position_at(123456.75, -3.5, -98765.25);
    // The place itself, not only differences between places.
    REQUIRE(far.cell[0] == 1929 && far.cell[1] == -1 && far.cell[2] == -1544);
    REQUIRE(std::fabs(far.local[0] - .75f) < 1e-4f && std::fabs(far.local[1] - 60.5f) < 1e-4f &&
            std::fabs(far.local[2] - 50.75f) < 1e-4f);
    const lw::Position near = lw::position_moved(far, .001f, 0, 0);
    float d[3];
    lw::position_between(far, near, d);
    REQUIRE(std::fabs(d[0] - .001f) < 1e-5f); // a millimetre, 123 km from the origin
    lw::Position q = far;
    lw_set_height(&q, 777.25f);
    REQUIRE(std::fabs(lw_height(&q) - 777.25f) < 1e-3f && q.cell[0] == far.cell[0] &&
            q.local[2] == far.local[2]);
    return true;
}

} // namespace

int main() {
    // First, while this process has one thread: it forks.
    bool ok = test_watchdog_ends_a_hang();
    ok = test_watchdog_asks_first() && ok;
    ok = test_limits() && ok;
    ok = test_frame_pacing() && ok;
    ok = test_machine() && ok;
    ok = test_arena() && ok;
    ok = test_budget_is_shared() && ok;
    ok = test_handles() && ok;
    ok = test_positions() && ok;
    ok = test_positions_far_away() && ok;
    return ok ? 0 : 1;
}
