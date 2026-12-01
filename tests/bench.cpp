// Costs of the foundations, as JSON. Run it from a release build, on a quiet machine.
#include "content/content.h"
#include "core/platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

volatile float sink;

// The best of several runs, in nanoseconds for each item.
template <typename F> double best(uint32_t items, F f) {
    double least = 1e18;
    for (int run = 0; run < 9; run++) {
        const uint64_t t = lw::os_now_ns();
        f();
        least = std::min(least, static_cast<double>(lw::os_now_ns() - t) / items);
    }
    return least;
}

void print(const char *name, double v) { std::printf("  \"%s\": %.3f,\n", name, v); }

// Four ways to store places, each turned into metres from a camera.
void positions() {
    constexpr uint32_t n = 1u << 18;
    auto *cells = new lw::Position[n];
    auto *doubles = new double[n * 3];
    auto *fixed = new int64_t[n * 3];
    auto *x = new float[n], *y = new float[n], *z = new float[n], *out = new float[n * 3];
    for (uint32_t i = 0; i < n; i++) {
        const double v[3] = {100000.0 + i % 4000, 5, 99000.0 + i / 4000.0};
        cells[i] = lw::position_at(v[0], v[1], v[2]);
        for (int k = 0; k < 3; k++) {
            doubles[i * 3 + static_cast<uint32_t>(k)] = v[k];
            fixed[i * 3 + static_cast<uint32_t>(k)] = static_cast<int64_t>(v[k] * 65536);
        }
        x[i] = y[i] = z[i] = static_cast<float>(i % 64);
    }
    const lw::Position eye = lw::position_at(101000, 2, 99010);
    const double e[3] = {101000, 2, 99010};
    print("position_cells_ns", best(n, [&] {
              for (uint32_t i = 0; i < n; i++)
                  lw::position_between(eye, cells[i], out + i * 3);
              sink = out[n];
          }));
    print("position_doubles_ns", best(n, [&] {
              for (uint32_t i = 0; i < n * 3; i++)
                  out[i] = static_cast<float>(doubles[i] - e[i % 3]);
              sink = out[n];
          }));
    print("position_fixed_ns", best(n, [&] {
              for (uint32_t i = 0; i < n * 3; i++)
                  out[i] = static_cast<float>(fixed[i] - static_cast<int64_t>(e[i % 3] * 65536)) *
                           (1.0f / 65536);
              sink = out[n];
          }));
    print("position_blocks_ns", best(n, [&] {
              for (uint32_t b = 0; b < n; b += 64) { // one cell for each 64, as objects are stored
                  const float ox = static_cast<float>(b & 63), oz = static_cast<float>(b & 31);
                  for (uint32_t i = b; i < b + 64; i++) {
                      out[i] = x[i] + ox;
                      out[n + i] = y[i] - 2;
                      out[n * 2 + i] = z[i] + oz;
                  }
              }
              sink = out[n];
          }));
}

float work(uint32_t i) {
    float v = static_cast<float>(i);
    for (int k = 0; k < 100; k++)
        v = std::sqrt(v * 1.01f + 3);
    return v;
}

void threads(lw::Jobs *j, lw::Arena *a) {
    print("jobs_workers", j->worker_count);
    print("jobs_for_empty_us", best(1000, [&] {
                                   for (int i = 0; i < 1000; i++)
                                       lw::jobs_for(j, 64, 1, [](uint32_t, uint32_t) {});
                               }) / 1000);
    print("jobs_add_wait_us",
          best(1000, [&] {
              for (int i = 0; i < 1000; i++) {
                  lw::JobGroup g;
                  lw::jobs_add(j, lw::JobKind::frame, [](void *, uint32_t) {}, nullptr, 0, &g);
                  lw::jobs_wait(j, &g);
              }
          }) / 1000);
    constexpr uint32_t n = 200000;
    auto *out = static_cast<float *>(lw::arena_push(a, n * 4, 64));
    const auto body = [&](uint32_t x, uint32_t y) {
        for (uint32_t i = x; i < y; i++)
            out[i] = work(i);
    };
    const double alone = best(n, [&] { body(0, n); });
    print("jobs_speedup", alone / best(n, [&] { lw::jobs_for(j, n, 256, body); }));
    // A piece of work as small as one frame's culling.
    const double small = best(1000, [&] { body(0, 1000); });
    print("jobs_speedup_small", small / best(1000, [&] { lw::jobs_for(j, 1000, 32, body); }));
}

} // namespace

int main(int argc, char **argv) {
    const char *game = argc > 1 ? argv[1] : "games/first_light";
    lw::Budget ram;
    ram.limit = uint64_t{1200} << 20;
    lw::Arena a;
    lw::arena_create(&a, &ram, "bench", size_t{2} << 30);
    static lw::Jobs jobs;
    auto *c = static_cast<lw::Content *>(lw::arena_push(&a, sizeof(lw::Content), 16));
    if (!lw::jobs_create(&jobs, &a, 0) || !lw::content_load(c, &a, game, 1, "build", &jobs))
        return 1;
    std::printf("{\n");
    positions();
    threads(&jobs, &a);
    lw::Objects &o = c->objects;
    constexpr int32_t side = 40;
    // Loading: cells, objects and bytes.
    uint64_t t = lw::os_now_ns();
    uint32_t blocks = 0, objects = 0;
    for (int32_t z = -side; z < side; z++)
        for (int32_t x = -side; x < side; x++)
            for (uint32_t b = lw::objects_cell(&o, x, z); b != lw::no_block; b = o.blocks[b].next) {
                blocks++;
                objects += static_cast<uint32_t>(__builtin_popcount(o.blocks[b].alive));
            }
    const double ns = static_cast<double>(lw::os_now_ns() - t);
    print("cell_load_us", ns / (side * side * 4) / 1000);
    print("object_load_ns", ns / objects);
    print("objects_resident", objects);
    print("bytes_per_object", static_cast<double>(blocks) * sizeof(lw::Block) / objects);
    constexpr uint32_t tries = 20000;
    auto places = [&](auto f) {
        uint32_t h = 7;
        for (uint32_t i = 0; i < tries; i++) {
            h = h * 1664525u + 1013904223u;
            lw::Position p = {};
            lw_move(&p, (static_cast<float>(h >> 16) / 65536 - .5f) * 4000, 0,
                    (static_cast<float>(h & 65535) / 65536 - .5f) * 4000);
            lw_set_height(&p, lw::world_ground(&c->world, p) + 1.7f);
            const float w = static_cast<float>(i), d[3] = {std::cos(w), -.2f, std::sin(w)};
            f(p, d);
        }
    };
    const double idle = best(tries, [&] {
        places([](const lw::Position &p, const float *d) { sink = p.local[0] + d[0]; });
    });
    print("look_us", (best(tries,
                           [&] {
                               places([&](const lw::Position &p, const float *d) {
                                   sink = lw::objects_ray(&o, p, d, 6, .1f).distance;
                               });
                           }) -
                      idle) /
                         1000);
    print("near_10m_us", (best(tries,
                               [&] {
                                   places([&](const lw::Position &p, const float *) {
                                       uint64_t ids[64];
                                       sink =
                                           static_cast<float>(lw::objects_near(&o, p, 10, ids, 64));
                                   });
                               }) -
                          idle) /
                             1000);
    // A pointless walk over everything, which is what a system that visits all objects costs.
    print("visit_object_ns", best(objects, [&] {
              float sum = 0;
              for (uint32_t b = 0; b < std::min(blocks, o.block_count);
                   b++) // blocks are handed out in order
                  for (uint32_t i = 0; i < lw::block_objects; i++)
                      sum += o.blocks[b].y[i];
              sink = sum;
          }));
    std::printf("  \"loose_record_bytes\": %zu\n}\n", sizeof(lw::Loose));
    lw::objects_destroy(&o);
    lw::jobs_destroy(&jobs);
    return 0;
}
