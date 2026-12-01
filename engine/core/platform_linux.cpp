#include "core/platform.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

namespace lw {
namespace {

uint64_t meminfo(const char *key) {
    FILE *f = std::fopen("/proc/meminfo", "r");
    if (!f)
        return 0;
    char line[256];
    unsigned long long kib = 0;
    while (std::fgets(line, sizeof line, f))
        if (std::strncmp(line, key, std::strlen(key)) == 0 &&
            std::sscanf(line + std::strlen(key), ": %llu", &kib) == 1)
            break;
    std::fclose(f);
    return kib * 1024;
}

int hotter(int a, int b) { return a > b ? a : b; }

void read_hwmon(Temperatures *t) {
    for (int i = 0; i < 64; i++) {
        char path[96], name[32] = {};
        std::snprintf(path, sizeof path, "/sys/class/hwmon/hwmon%d/name", i);
        FILE *f = std::fopen(path, "r");
        if (!f)
            continue;
        const bool named = std::fscanf(f, "%31s", name) == 1;
        std::fclose(f);
        const bool cpu = !std::strcmp(name, "k10temp") || !std::strcmp(name, "coretemp");
        const bool gpu = !std::strcmp(name, "amdgpu");
        if (!named || (!cpu && !gpu))
            continue;
        std::snprintf(path, sizeof path, "/sys/class/hwmon/hwmon%d/temp1_input", i);
        f = std::fopen(path, "r");
        if (!f)
            continue;
        int milli = 0;
        if (std::fscanf(f, "%d", &milli) == 1) {
            int *slot = cpu ? &t->cpu : &t->gpu;
            *slot = hotter(*slot, milli / 1000);
        }
        std::fclose(f);
    }
}

// The NVIDIA driver ships this library. Without it, its GPUs are unknown.
struct Nvml {
    int (*count)(unsigned *) = nullptr;
    int (*handle)(unsigned, void **) = nullptr;
    int (*temperature)(void *, int, unsigned *) = nullptr;
    bool ready = false;
};

Nvml load_nvml() {
    Nvml n;
    void *lib = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib)
        return n;
    auto init = reinterpret_cast<int (*)()>(dlsym(lib, "nvmlInit_v2"));
    n.count = reinterpret_cast<decltype(n.count)>(dlsym(lib, "nvmlDeviceGetCount_v2"));
    n.handle = reinterpret_cast<decltype(n.handle)>(dlsym(lib, "nvmlDeviceGetHandleByIndex_v2"));
    n.temperature =
        reinterpret_cast<decltype(n.temperature)>(dlsym(lib, "nvmlDeviceGetTemperature"));
    n.ready = init && n.count && n.handle && n.temperature && init() == 0;
    return n;
}

} // namespace

void *os_reserve(size_t bytes) {
    void *p = mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

bool os_commit(void *at, size_t bytes) { return mprotect(at, bytes, PROT_READ | PROT_WRITE) == 0; }

void os_release(void *at, size_t bytes) { munmap(at, bytes); }

size_t os_page_size() { return static_cast<size_t>(sysconf(_SC_PAGESIZE)); }

uint64_t os_ram_total() { return meminfo("MemTotal"); }
uint64_t os_ram_available() { return meminfo("MemAvailable"); }

uint64_t os_ram_resident() {
    FILE *f = std::fopen("/proc/self/statm", "r");
    if (!f)
        return 0;
    unsigned long long size = 0, resident = 0;
    if (std::fscanf(f, "%llu %llu", &size, &resident) != 2)
        resident = 0;
    std::fclose(f);
    return resident * os_page_size();
}

uint32_t os_logical_cpus() { return static_cast<uint32_t>(sysconf(_SC_NPROCESSORS_ONLN)); }

void *os_library_open(const char *path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
void *os_library_symbol(void *library, const char *name) { return dlsym(library, name); }
void os_library_close(void *library) { dlclose(library); }

void os_exit_now(int code) { _exit(code); }

uint64_t os_now_ns() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1'000'000'000u + static_cast<uint64_t>(t.tv_nsec);
}

void os_sleep_until_ns(uint64_t when) {
    timespec t;
    t.tv_sec = static_cast<time_t>(when / 1'000'000'000u);
    t.tv_nsec = static_cast<long>(when % 1'000'000'000u);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) != 0) {
    }
}

Temperatures os_temperatures() {
    static const Nvml nvml = load_nvml();
    Temperatures t;
    read_hwmon(&t);
    unsigned count = 0;
    if (nvml.ready && nvml.count(&count) == 0) {
        for (unsigned i = 0; i < count; i++) {
            void *device = nullptr;
            unsigned celsius = 0;
            if (nvml.handle(i, &device) == 0 && nvml.temperature(device, 0, &celsius) == 0)
                t.gpu = hotter(t.gpu, static_cast<int>(celsius));
        }
    }
    return t;
}

} // namespace lw
