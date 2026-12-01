#include "core/jobs.h"
#include "core/platform.h"
#include <algorithm>
#include <immintrin.h>
#include <new>

namespace lw {
namespace {

constexpr uint32_t mask = job_queue_size - 1;

bool push(JobQueue *q, const Job &job) {
    uint32_t at = q->tail.load(std::memory_order_relaxed);
    for (;;) {
        JobQueue::Slot &s = q->slots[at & mask];
        const auto ahead = static_cast<int32_t>(s.turn.load(std::memory_order_acquire) - at);
        if (ahead < 0)
            return false; // full
        if (ahead > 0)
            at = q->tail.load(std::memory_order_relaxed);
        else if (q->tail.compare_exchange_weak(at, at + 1, std::memory_order_relaxed)) {
            s.job = job;
            s.turn.store(at + 1, std::memory_order_release);
            return true;
        }
    }
}

bool pop(JobQueue *q, Job *job) {
    uint32_t at = q->head.load(std::memory_order_relaxed);
    for (;;) {
        JobQueue::Slot &s = q->slots[at & mask];
        const auto ahead = static_cast<int32_t>(s.turn.load(std::memory_order_acquire) - (at + 1));
        if (ahead < 0)
            return false; // empty
        if (ahead > 0)
            at = q->head.load(std::memory_order_relaxed);
        else if (q->head.compare_exchange_weak(at, at + 1, std::memory_order_relaxed)) {
            *job = s.job;
            s.turn.store(at + job_queue_size, std::memory_order_release);
            return true;
        }
    }
}

void run(const Job &job) {
    job.function(job.data, job.index);
    job.group->left.fetch_sub(1, std::memory_order_release); // the last use of the group
}

bool work_once(Jobs *j) {
    Job job;
    if (pop(&j->queues[0], &job)) {
        run(job);
        return true;
    }
    bool worked = false;
    if (j->in_background.fetch_add(1, std::memory_order_acquire) < j->background_limit)
        if (pop(&j->queues[1], &job)) {
            run(job);
            worked = true;
        }
    j->in_background.fetch_sub(1, std::memory_order_release);
    return worked;
}

void worker(Jobs *j) {
    constexpr int spins = 400; // a few microseconds: shorter than going to sleep and waking
    while (!j->stopping.load(std::memory_order_acquire)) {
        const uint32_t seen = j->signal.load(std::memory_order_acquire);
        bool worked = false;
        for (int i = 0; i < spins && !worked; i++) {
            worked = work_once(j);
            if (!worked)
                _mm_pause();
        }
        // Anything added since `seen` changes the signal, so it cannot be slept through.
        if (!worked)
            j->signal.wait(seen, std::memory_order_acquire);
    }
}

} // namespace

bool jobs_create(Jobs *j, Arena *a, uint32_t threads) {
    for (JobQueue &q : j->queues) {
        void *p = arena_push(a, sizeof(JobQueue::Slot) * job_queue_size, 64);
        if (!p)
            return false;
        q.slots = static_cast<JobQueue::Slot *>(p);
        for (uint32_t i = 0; i < job_queue_size; i++) {
            new (&q.slots[i]) JobQueue::Slot;
            q.slots[i].turn.store(i, std::memory_order_relaxed);
        }
    }
    if (threads == 0)
        threads = os_logical_cpus();
    j->worker_count = std::clamp(threads, 1u, max_workers + 1) - 1;
    j->background_limit = std::max(1u, j->worker_count / 2);
    for (uint32_t i = 0; i < j->worker_count; i++)
        j->workers[i] = std::thread(worker, j);
    return true;
}

void jobs_destroy(Jobs *j) {
    j->stopping.store(true, std::memory_order_release);
    j->signal.fetch_add(1, std::memory_order_release);
    j->signal.notify_all();
    for (uint32_t i = 0; i < j->worker_count; i++)
        j->workers[i].join();
    j->worker_count = 0;
}

void jobs_add(Jobs *j, JobKind kind, JobFunction f, void *data, uint32_t index, JobGroup *group) {
    group->left.fetch_add(1, std::memory_order_relaxed);
    const Job job{f, data, group, index};
    if (j->worker_count == 0 || !push(&j->queues[static_cast<uint32_t>(kind)], job)) {
        run(job);
        return;
    }
    j->signal.fetch_add(1, std::memory_order_release);
    j->signal.notify_one();
}

void jobs_wait(Jobs *j, JobGroup *group) {
    while (!jobs_done(*group)) {
        Job job;
        bool worked = false;
        for (int i = 0; i < 1000 && !worked && !jobs_done(*group); i++) {
            worked = pop(&j->queues[0], &job);
            if (!worked)
                _mm_pause();
        }
        if (worked)
            run(job);
        else if (!jobs_done(*group))
            std::this_thread::yield();
    }
}

} // namespace lw
