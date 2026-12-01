#pragma once
#include "core/memory.h"
#include <atomic>
#include <thread>

namespace lw {

// One pool of threads for everything. Results must never depend on how many there are, or on
// the order in which they run.
constexpr uint32_t max_workers = 63;
constexpr uint32_t job_queue_size = 4096; // a power of two

enum class JobKind : uint32_t {
    frame,      // someone is waiting
    background, // at most half the workers at once, so that frames are never starved
};

using JobFunction = void (*)(void *data, uint32_t index);

// Counts jobs that have not finished. It must outlive them: wait before letting it go.
struct JobGroup {
    std::atomic<uint32_t> left{0};
};

struct Job {
    JobFunction function;
    void *data;
    JobGroup *group;
    uint32_t index;
};

// A bounded queue for any number of threads at both ends (Vyukov).
struct JobQueue {
    struct Slot {
        std::atomic<uint32_t> turn;
        Job job;
    };
    Slot *slots = nullptr;
    alignas(64) std::atomic<uint32_t> head{0};
    alignas(64) std::atomic<uint32_t> tail{0};
};

struct Jobs {
    JobQueue queues[2];
    alignas(64) std::atomic<uint32_t> signal{0};
    alignas(64) std::atomic<uint32_t> in_background{0};
    std::atomic<bool> stopping{false};
    uint32_t worker_count = 0, background_limit = 0;
    std::thread workers[max_workers];
};

// `threads` counts the caller, so 1 makes no workers and runs everything at once, in order. 0
// is one for each core.
bool jobs_create(Jobs *j, Arena *a, uint32_t threads);
void jobs_destroy(Jobs *j); // every group must have been waited for

// Runs the job now if there are no workers or the queue is full.
void jobs_add(Jobs *j, JobKind kind, JobFunction f, void *data, uint32_t index, JobGroup *group);
void jobs_wait(Jobs *j, JobGroup *group); // works on frame jobs meanwhile
inline bool jobs_done(const JobGroup &g) { return g.left.load(std::memory_order_acquire) == 0; }

// Calls f(begin, end) over [0, count) in pieces of at most `grain`, on every core and the
// caller. Returns when all are done. A null `j` runs it here.
template <typename F> void jobs_for(Jobs *j, uint32_t count, uint32_t grain, F f) {
    struct Shared {
        std::atomic<uint32_t> next{0};
        uint32_t count, grain;
        F *f;
        static void run(void *data, uint32_t) {
            auto *s = static_cast<Shared *>(data);
            for (;;) {
                const uint32_t begin = s->next.fetch_add(s->grain, std::memory_order_relaxed);
                if (begin >= s->count)
                    return;
                (*s->f)(begin, s->count - begin < s->grain ? s->count : begin + s->grain);
            }
        }
    };
    if (count == 0)
        return;
    Shared s;
    s.count = count;
    s.grain = grain ? grain : 1;
    s.f = &f;
    JobGroup g;
    const uint32_t pieces = (count - 1) / s.grain; // besides the one the caller takes
    const uint32_t helpers = !j ? 0 : pieces < j->worker_count ? pieces : j->worker_count;
    for (uint32_t i = 0; i < helpers; i++)
        jobs_add(j, JobKind::frame, Shared::run, &s, i, &g);
    Shared::run(&s, 0);
    if (helpers)
        jobs_wait(j, &g);
}

} // namespace lw
