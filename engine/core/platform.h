#pragma once
#include <cstddef>
#include <cstdint>

// Everything the engine asks of the operating system. Only platform_*.cpp differs per OS.
namespace lw {

constexpr int temperature_unknown = -1;

struct Temperatures {
    int cpu = temperature_unknown; // Celsius
    int gpu = temperature_unknown; // the hottest GPU
};

void *os_reserve(size_t bytes); // address space only; null on failure
bool os_commit(void *at, size_t bytes);
void os_release(void *at, size_t bytes);
size_t os_page_size();

uint64_t os_ram_total();
uint64_t os_ram_available();
uint64_t os_ram_resident(); // this process, including drivers and libraries
uint32_t os_logical_cpus();

uint64_t os_now_ns();
void os_sleep_until_ns(uint64_t when);
void *os_library_open(const char *path); // null on failure
void *os_library_symbol(void *library, const char *name);
void os_library_close(void *library);

void os_exit_now(int code); // ends the process without cleanup

// Reads every sensor it can find. A missing sensor is unknown, never zero.
// Call from one thread.
Temperatures os_temperatures();

} // namespace lw
