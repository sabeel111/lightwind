// Rivers must reach the sea, and a seed must always give the same world.
#include "world/world.h"
#include <cmath>
#include <cstdio>
#include <cstring>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main() {
    constexpr size_t cells = size_t{lw::world_texels} * lw::world_texels;
    lw::Budget ram;
    ram.limit = uint64_t{1400} << 20;
    lw::Arena a, b;
    REQUIRE(lw::arena_create(&a, &ram, "first", size_t{1} << 30));
    REQUIRE(lw::arena_create(&b, &ram, "second", size_t{1} << 30));
    lw::World w;
    lw::Drainage d;
    REQUIRE(lw::world_generate(&w, &a, 1, &d));

    constexpr uint32_t n = lw::coarse_texels;
    uint32_t rivers = 0;
    double outflow = 0;
    for (uint32_t i = 0; i < n * n; i++) {
        uint32_t at = i, steps = 0;
        while (d.receiver[at] != at && steps <= n * n) {
            REQUIRE(d.height[d.receiver[at]] <= d.height[at]); // never uphill
            REQUIRE(d.area[d.receiver[at]] > d.area[at]);      // rivers only grow
            at = d.receiver[at];
            steps++;
        }
        REQUIRE(steps <= n * n);
        REQUIRE(d.height[at] < 0.5f || at % n == 0 || at / n == 0 || at % n == n - 1 ||
                at / n == n - 1);
        if (d.receiver[i] == i)
            outflow += static_cast<double>(d.area[i]);
        rivers += d.area[i] > 4e5f && d.receiver[i] != i;
    }
    REQUIRE(rivers > 2000);
    const double whole = static_cast<double>(lw::world_size) * static_cast<double>(lw::world_size);
    REQUIRE(std::fabs(outflow - whole) < whole * .001); // every drop arrives

    size_t wet = 0, high = 0;
    for (size_t i = 0; i < cells; i++) {
        wet += w.water[i] > w.height[i];
        high += w.height[i] > 30000; // above 800 m
    }
    REQUIRE(wet > cells / 10 && wet < cells * 9 / 10);
    REQUIRE(high > 1000);
    REQUIRE(lw::world_ground(&w, w.spawn[0], w.spawn[2]) < w.spawn[1]);

    const char *path = "build/test-world.lww";
    REQUIRE(lw::world_save(&w, path, 1));
    lw::World loaded;
    REQUIRE(!lw::world_load(&loaded, &b, path, 2)); // another seed is not this world
    REQUIRE(lw::world_load(&loaded, &b, path, 1));
    std::remove(path);
    REQUIRE(!std::memcmp(w.height, loaded.height, cells * 2) &&
            !std::memcmp(w.material, loaded.material, cells * 4));
    REQUIRE(w.spawn_yaw == loaded.spawn_yaw);
    lw::arena_destroy(&b);

    REQUIRE(lw::arena_create(&b, &ram, "second", size_t{1} << 30));
    lw::World again;
    REQUIRE(lw::world_generate(&again, &b, 1, nullptr));
    REQUIRE(!std::memcmp(w.height, again.height, cells * 2) &&
            !std::memcmp(w.water, again.water, cells * 2));
    REQUIRE(!std::memcmp(w.normal, again.normal, cells * 4) &&
            !std::memcmp(w.material, again.material, cells * 4));
    lw::arena_destroy(&a);
    lw::arena_destroy(&b);
    return 0;
}
