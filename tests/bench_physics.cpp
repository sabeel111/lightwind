// What physics costs, as JSON. Run it from a release build, on a quiet machine.
#include "content/content.h"
#include "core/platform.h"
#include "physics/physics.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

double at(std::vector<double> v, double p) {
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, static_cast<size_t>(p * static_cast<double>(v.size())))];
}

} // namespace

int main(int argc, char **argv) {
    const uint32_t threads = argc > 1 ? static_cast<uint32_t>(std::atoi(argv[1])) : 0;
    lw::Budget ram;
    ram.limit = uint64_t{1400} << 20;
    lw::Arena a;
    static lw::Jobs jobs;
    lw::arena_create(&a, &ram, "bench", size_t{2} << 30);
    auto *c = static_cast<lw::Content *>(lw::arena_push(&a, sizeof(lw::Content), 16));
    if (!c || !lw::jobs_create(&jobs, &a, threads) ||
        !lw::content_load(c, &a, "games/first_light", 1, "build", &jobs))
        return 1;
    uint64_t t = lw::os_now_ns();
    lw::Physics *p = lw::physics_create(&c->objects, &a, &jobs);
    std::printf("{\n  \"create_ms\": %.1f,\n  \"memory_mib\": %.1f,\n",
                static_cast<double>(lw::os_now_ns() - t) / 1e6,
                static_cast<double>(lw::physics_stats(p).memory) / 1048576);
    lw::Position here = lw::position_moved(c->world.centre, -567, 0, 2953);
    lw_set_height(&here, lw::world_ground(&c->world, here));
    auto step = [&] {
        lw::physics_attend(p, here);
        const uint64_t began = lw::os_now_ns();
        lw::physics_step(p, 1.0f / 60);
        return static_cast<double>(lw::os_now_ns() - began) / 1e6;
    };
    std::printf("  \"first_step_ms\": %.2f,\n", step());
    std::vector<double> v;
    for (int i = 0; i < 600; i++)
        v.push_back(step());
    std::printf("  \"quiet_ms\": %.4f,\n  \"bodies_nearby\": %u,\n", at(v, .5),
                lw::physics_stats(p).bodies);
    // Walking briskly, so that cells and tiles come and go.
    v.clear();
    for (int i = 0; i < 2400; i++) {
        lw_move(&here, .25f, 0, .1f);
        lw_set_height(&here, lw::world_ground(&c->world, here));
        v.push_back(step());
    }
    std::printf("  \"travel_15ms_median\": %.4f,\n  \"travel_15ms_p99\": %.3f,\n  "
                "\"travel_15ms_max\": %.3f,\n",
                at(v, .5), at(v, .99), at(v, 1));
    const float still[4] = {0, 0, 0, 1};
    for (const int many : {1000, 4000}) {
        std::vector<uint64_t> ids;
        for (int i = 0; i < many; i++) {
            lw::Position q = lw::position_moved(here, static_cast<float>(i % 20) * 1.1f - 11, 0,
                                                static_cast<float>(i / 20 % 20) * 1.1f - 11);
            lw_set_height(&q,
                          lw::world_ground(&c->world, q) + 3 + static_cast<float>(i / 400) * .9f);
            ids.push_back(
                lw::objects_make(&c->objects, 0, q, still, 1.2f + static_cast<float>(i % 5) * .2f));
            lw::physics_moved(p, ids.back());
        }
        // Kept moving: a pile at rest would fall asleep and cost nothing.
        v.clear();
        uint32_t awake = 0;
        for (int i = 0; i < 300; i++) {
            for (size_t k = static_cast<size_t>(i % 8); k < ids.size(); k += 8) {
                const float nudge[3] = {static_cast<float>(k % 3) - 1, 1.5f,
                                        static_cast<float>(k % 5) - 2};
                lw::physics_push(p, ids[k], nudge);
            }
            v.push_back(step());
            awake += lw::physics_stats(p).awake;
        }
        std::printf("  \"moving_%d\": {\"awake\": %u, \"median_ms\": %.3f, \"p99_ms\": %.3f},\n",
                    many, awake / 300, at(v, .5), at(v, .99));
        for (const uint64_t id : ids) {
            lw::objects_remove(&c->objects, id);
            lw::physics_moved(p, id);
        }
        for (int i = 0; i < 120; i++)
            step();
    }
    lw::Position feet = here;
    float speed[3] = {};
    const float want[2] = {3, 1};
    v.clear();
    for (int i = 0; i < 600; i++) {
        const uint64_t began = lw::os_now_ns();
        lw::physics_walk(p, 0, &feet, speed, want, 0, 1.0f / 60);
        v.push_back(static_cast<double>(lw::os_now_ns() - began) / 1e3);
        here = feet;
        step();
    }
    std::printf("  \"walk_us\": %.1f,\n  \"walk_p99_us\": %.1f,\n", at(v, .5), at(v, .99));
    v.clear();
    for (int i = 0; i < 2000; i++) {
        const float w = static_cast<float>(i), d[3] = {std::cos(w), -.15f, std::sin(w)};
        lw::Position eye = lw::position_moved(here, 0, 1.7f, 0);
        const uint64_t began = lw::os_now_ns();
        lw::physics_look(p, eye, d, 5, .06f);
        v.push_back(static_cast<double>(lw::os_now_ns() - began) / 1e3);
    }
    std::printf("  \"look_us\": %.2f,\n", at(v, .5));
    const size_t bytes = lw::physics_save(p, nullptr, 0);
    std::printf("  \"save_bytes\": %zu,\n  \"errors\": %u,\n  \"memory_end_mib\": %.1f\n}\n", bytes,
                lw::physics_stats(p).errors,
                static_cast<double>(lw::physics_stats(p).memory) / 1048576);
    lw::physics_destroy(p);
    lw::objects_destroy(&c->objects);
    lw::jobs_destroy(&jobs);
    return 0;
}
