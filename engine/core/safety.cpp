#include "core/safety.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>

namespace lw {

Limits limits_for(uint64_t ram_available, uint64_t vram_total) {
    Limits l;
    l.ram = ram_available / 2;
    l.vram = vram_total / 4 * 3;
    l.fps = 60;
    l.timeout_s = 60;
    l.cpu_celsius = 95;
    l.gpu_celsius = 85;
    return l;
}

const char *stop_name(Stop s) {
    switch (s) {
    case Stop::none:
        return "none";
    case Stop::timeout:
        return "timeout";
    case Stop::ram:
        return "ram";
    case Stop::cpu_hot:
        return "cpu_hot";
    case Stop::gpu_hot:
        return "gpu_hot";
    }
    return "unknown";
}

Stop limits_check(const Limits &l, const Sample &s) {
    if (l.timeout_s && s.elapsed_ns >= uint64_t{l.timeout_s} * 1'000'000'000u)
        return Stop::timeout;
    if (l.ram && s.ram > l.ram)
        return Stop::ram;
    if (l.cpu_celsius && s.temperature.cpu >= l.cpu_celsius)
        return Stop::cpu_hot;
    if (l.gpu_celsius && s.temperature.gpu >= l.gpu_celsius)
        return Stop::gpu_hot;
    return Stop::none;
}

struct Watchdog {
    Limits limits;
    std::atomic<Stop> stop{Stop::none};
    std::atomic<bool> ending{false};
    std::thread thread;
};

namespace {

void watch(Watchdog *w) {
    constexpr uint64_t period_ns = 50'000'000;
    constexpr uint64_t sensor_period_ns = 1'000'000'000;
    const uint64_t start = os_now_ns();
    uint64_t next_sensor = start, asked = 0;
    Sample s;
    while (!w->ending.load()) {
        const uint64_t now = os_now_ns();
        s.elapsed_ns = now - start;
        s.ram = os_ram_resident();
        if (now >= next_sensor) {
            s.temperature = os_temperatures();
            next_sensor = now + sensor_period_ns;
        }
        if (!asked) {
            const Stop found = limits_check(w->limits, s);
            if (found != Stop::none) {
                w->stop.store(found);
                asked = now;
            }
        } else if (now - asked >= watchdog_grace_ns) {
            std::fprintf(stderr, "safety: ended the process: %s\n", stop_name(w->stop.load()));
            os_exit_now(watchdog_exit_code);
        }
        os_sleep_until_ns(now + period_ns);
    }
}

} // namespace

Watchdog *watchdog_start(const Limits &l) {
    auto *w = new Watchdog;
    w->limits = l;
    w->thread = std::thread(watch, w);
    return w;
}

Stop watchdog_stop(const Watchdog *w) { return w->stop.load(); }

void watchdog_end(Watchdog *w) {
    w->ending.store(true);
    w->thread.join();
    delete w;
}

void frame_pace(FramePacer *p, uint32_t fps) {
    if (fps == 0)
        return;
    const uint64_t now = os_now_ns();
    if (p->next_ns > now)
        os_sleep_until_ns(p->next_ns);
    p->next_ns = std::max(p->next_ns, now) + 1'000'000'000u / fps;
}

} // namespace lw
