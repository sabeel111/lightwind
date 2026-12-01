// Built by ./check with a cross-compiler. Not yet run on Windows.
#include "core/platform.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

namespace lw {
namespace {

// Comes with the NVIDIA driver. Without it, GPU temperature is unknown.
struct Nvml {
    int (*count)(unsigned *) = nullptr;
    int (*handle)(unsigned, void **) = nullptr;
    int (*temperature)(void *, int, unsigned *) = nullptr;
    bool ready = false;
};

template <typename F> F symbol(HMODULE lib, const char *name) {
    return reinterpret_cast<F>(reinterpret_cast<void *>(GetProcAddress(lib, name)));
}

Nvml load_nvml() {
    Nvml n;
    HMODULE lib = LoadLibraryExA("nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib)
        return n;
    auto init = symbol<int (*)()>(lib, "nvmlInit_v2");
    n.count = symbol<decltype(n.count)>(lib, "nvmlDeviceGetCount_v2");
    n.handle = symbol<decltype(n.handle)>(lib, "nvmlDeviceGetHandleByIndex_v2");
    n.temperature = symbol<decltype(n.temperature)>(lib, "nvmlDeviceGetTemperature");
    n.ready = init && n.count && n.handle && n.temperature && init() == 0;
    return n;
}

MEMORYSTATUSEX memory_status() {
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    GlobalMemoryStatusEx(&m);
    return m;
}

} // namespace

void *os_reserve(size_t bytes) { return VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_NOACCESS); }

bool os_commit(void *at, size_t bytes) {
    return VirtualAlloc(at, bytes, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}

void os_release(void *at, size_t) { VirtualFree(at, 0, MEM_RELEASE); }

size_t os_page_size() {
    SYSTEM_INFO s;
    GetSystemInfo(&s);
    return s.dwPageSize;
}

uint64_t os_ram_total() { return memory_status().ullTotalPhys; }
uint64_t os_ram_available() { return memory_status().ullAvailPhys; }

uint64_t os_ram_resident() {
    PROCESS_MEMORY_COUNTERS c{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c) ? c.WorkingSetSize : 0;
}

uint32_t os_logical_cpus() { return GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); }

uint64_t os_now_ns() {
    LARGE_INTEGER ticks, rate;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&rate);
    const auto t = static_cast<uint64_t>(ticks.QuadPart), r = static_cast<uint64_t>(rate.QuadPart);
    return t / r * 1'000'000'000u + t % r * 1'000'000'000u / r;
}

void os_sleep_until_ns(uint64_t when) {
    for (uint64_t now = os_now_ns(); now < when; now = os_now_ns())
        Sleep(static_cast<DWORD>((when - now + 999'999) / 1'000'000));
}

void *os_library_open(const char *path) { return LoadLibraryA(path); }
void *os_library_symbol(void *library, const char *name) {
    return symbol<void *>(static_cast<HMODULE>(library), name);
}
void os_library_close(void *library) { FreeLibrary(static_cast<HMODULE>(library)); }

void os_exit_now(int code) { TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code)); }

Temperatures os_temperatures() {
    static const Nvml nvml = load_nvml();
    Temperatures t; // Windows has no standard CPU sensor, so the CPU stays unknown
    unsigned count = 0;
    if (nvml.ready && nvml.count(&count) == 0) {
        for (unsigned i = 0; i < count; i++) {
            void *device = nullptr;
            unsigned celsius = 0;
            if (nvml.handle(i, &device) == 0 && nvml.temperature(device, 0, &celsius) == 0 &&
                static_cast<int>(celsius) > t.gpu)
                t.gpu = static_cast<int>(celsius);
        }
    }
    return t;
}

} // namespace lw
