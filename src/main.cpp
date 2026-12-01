// The lightwind command. Results are JSON on stdout; messages go to stderr.
#include "core/safety.h"
#include "gpu/device.h"
#include <cstdio>
#include <cstring>

namespace {

void print_celsius(const char *key, int value, const char *end) {
    if (value == lw::temperature_unknown)
        std::printf("  \"%s\": null%s\n", key, end);
    else
        std::printf("  \"%s\": %d%s\n", key, value, end);
}

int probe(const char *gpu) {
    lw::Device d;
    if (!lw::device_create(&d, false, gpu))
        return 1;
    const uint64_t available = lw::os_ram_available();
    const lw::Limits l = lw::limits_for(available, d.vram);
    const lw::Temperatures t = lw::os_temperatures();
    std::printf("{\n  \"gpu\": \"%s\",\n", d.name);
    std::printf("  \"logical_cpus\": %u,\n", lw::os_logical_cpus());
    std::printf("  \"ram_total\": %llu,\n", static_cast<unsigned long long>(lw::os_ram_total()));
    std::printf("  \"ram_available\": %llu,\n", static_cast<unsigned long long>(available));
    std::printf("  \"vram_total\": %llu,\n", static_cast<unsigned long long>(d.vram));
    print_celsius("cpu_celsius", t.cpu, ",");
    print_celsius("gpu_celsius", t.gpu, ",");
    std::printf("  \"limit_ram\": %llu,\n", static_cast<unsigned long long>(l.ram));
    std::printf("  \"limit_vram\": %llu,\n", static_cast<unsigned long long>(l.vram));
    std::printf("  \"limit_fps\": %u,\n  \"limit_timeout_s\": %u,\n", l.fps, l.timeout_s);
    std::printf("  \"limit_cpu_celsius\": %d,\n  \"limit_gpu_celsius\": %d\n}\n", l.cpu_celsius,
                l.gpu_celsius);
    return lw::device_destroy(&d) ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    if (argc == 2 && !std::strcmp(argv[1], "gpus"))
        return lw::device_list() ? 0 : 1;
    if (argc == 2 && !std::strcmp(argv[1], "probe"))
        return probe(nullptr);
    if (argc == 4 && !std::strcmp(argv[1], "probe") && !std::strcmp(argv[2], "--gpu"))
        return probe(argv[3]);
    std::fprintf(stderr, "usage: lightwind gpus | probe [--gpu NAME]\n");
    return 2;
}
