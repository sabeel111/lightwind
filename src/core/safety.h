#pragma once
#include "core/platform.h"

namespace lw {

// Derived from the machine, then overridden by settings. Zero disables a limit.
struct Limits {
    uint64_t ram = 0;
    uint64_t vram = 0;
    uint32_t fps = 0;
    uint32_t timeout_s = 0;
    int cpu_celsius = 0;
    int gpu_celsius = 0;
};

Limits limits_for(uint64_t ram_available, uint64_t vram_total);

enum class Stop : uint32_t { none, timeout, ram, cpu_hot, gpu_hot };
const char *stop_name(Stop s);

struct Sample {
    uint64_t elapsed_ns = 0;
    uint64_t ram = 0;
    Temperatures temperature;
};

Stop limits_check(const Limits &l, const Sample &s);

// A thread that enforces the limits even when the main thread hangs. It first asks,
// through watchdog_stop, and after a grace period ends the process.
constexpr int watchdog_exit_code = 3;
constexpr uint64_t watchdog_grace_ns = 2'000'000'000;

struct Watchdog;
Watchdog *watchdog_start(const Limits &l);
Stop watchdog_stop(const Watchdog *w); // poll this every frame
void watchdog_end(Watchdog *w);

// Sleeps so that frames start no faster than the cap. A late frame is not repaid.
struct FramePacer {
    uint64_t next_ns = 0;
};
void frame_pace(FramePacer *p, uint32_t fps);

} // namespace lw
