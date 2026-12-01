// The object store: what is found must not depend on what happens to be loaded.
#include "content/content.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr float still[4] = {0, 0, 0, 1};

// A small made-up world, so that this needs no generation.
struct Setup {
    lw::Budget ram;
    lw::Arena arena;
    lw::World world;
    lw::Kinds kinds;
    lw::Objects many, few;
};

bool make(Setup *s, int32_t centre) {
    s->ram.limit = uint64_t{600} << 20;
    REQUIRE(lw::arena_create(&s->arena, &s->ram, "test", size_t{1} << 30));
    constexpr size_t cells = size_t{lw::world_texels} * lw::world_texels;
    s->world = {};
    s->world.size = 8192;
    s->world.range = 1000;
    s->world.centre.cell[0] = s->world.centre.cell[2] = centre;
    s->world.height = static_cast<uint16_t *>(lw::arena_push(&s->arena, cells * 2, 16));
    s->world.water = static_cast<uint16_t *>(lw::arena_push(&s->arena, cells * 2, 16));
    s->world.material = static_cast<uint8_t *>(lw::arena_push(&s->arena, cells * 4, 16));
    s->world.normal = static_cast<int16_t *>(lw::arena_push(&s->arena, cells * 4, 16));
    REQUIRE(s->world.normal);
    std::memset(s->world.normal, 0, cells * 4);
    REQUIRE(s->world.height && s->world.water && s->world.material);
    for (size_t i = 0; i < cells; i++) {
        s->world.height[i] = static_cast<uint16_t>(20000 + i % lw::world_texels);
        s->world.water[i] = 0;
        s->world.material[i * 4 + 1] = 128;
    }
    s->kinds = {};
    s->kinds.count = 2;
    s->kinds.kinds[0].per_hectare = 500;
    s->kinds.kinds[0].radius = .5f;
    s->kinds.kinds[0].scale[1] = 2;
    s->kinds.kinds[1].per_hectare = 40;
    s->kinds.kinds[1].radius = 2;
    REQUIRE(lw::objects_create(&s->many, &s->arena, &s->world, &s->kinds, 9, 16384, 4096));
    REQUIRE(lw::objects_create(&s->few, &s->arena, &s->world, &s->kinds, 9, 256, 4096));
    lw::Objects tiny;
    REQUIRE(!lw::objects_create(&tiny, &s->arena, &s->world, &s->kinds, 9, 8, 16));
    return true;
}

struct Random {
    uint32_t h = 1;
    float next() {
        h = h * 1664525u + 1013904223u;
        return static_cast<float>(h >> 8) / 16777216;
    }
};

lw::Position somewhere(const lw::World &w, Random *r, float spread) {
    lw::Position p =
        lw::position_moved(w.centre, (r->next() - .5f) * spread, 0, (r->next() - .5f) * spread);
    lw_set_height(&p, lw::world_ground(&w, p) + r->next() * 2);
    return p;
}

// Checks the fast searches against the plainest possible one.
bool check_search(lw::Objects *o, const lw::Position &at, const float d[3]) {
    constexpr uint32_t most = 4096;
    static uint64_t ids[most];
    const uint32_t all = lw::objects_near(o, at, 40, ids, most);
    REQUIRE(all <= most);
    lw::Found plain;
    plain.distance = 12;
    uint32_t close = 0;
    for (uint32_t i = 0; i < all; i++) {
        LwObject x;
        REQUIRE(lw::objects_get(o, ids[i], &x) && x.id == ids[i]);
        REQUIRE(i == 0 || ids[i] > ids[i - 1]);
        float v[3], along = 0, away = 0, length = 0;
        lw::position_between(at, x.position, v);
        for (int k = 0; k < 3; k++)
            along += v[k] * d[k];
        along = std::fmin(std::fmax(along, 0.0f), 12.0f);
        for (int k = 0; k < 3; k++) {
            away += (v[k] - d[k] * along) * (v[k] - d[k] * along);
            length += v[k] * v[k];
        }
        close += std::sqrt(length) < 5 + x.radius - 1e-3f;
        // Leave out near misses, where rounding may decide.
        if (std::sqrt(away) < x.radius + .1f - 1e-3f && along < plain.distance - 1e-3f)
            plain = {ids[i], along};
    }
    const lw::Found fast = lw::objects_ray(o, at, d, 12, .1f);
    REQUIRE(plain.id == 0 || fast.id);
    REQUIRE(plain.id == 0 || fast.distance <= plain.distance + 2e-3f);
    REQUIRE(lw::objects_near(o, at, 5, ids, most) >= close);
    return true;
}

bool test_cache_never_shows(Setup *s) {
    Random r;
    uint32_t hits = 0;
    for (int n = 0; n < 3000; n++) {
        const lw::Position at = somewhere(s->world, &r, 3000);
        const float a = r.next() * 6.28f, d[3] = {std::cos(a), -.1f, std::sin(a)};
        const lw::Found x = lw::objects_ray(&s->many, at, d, 12, .1f);
        const lw::Found y = lw::objects_ray(&s->few, at, d, 12, .1f);
        REQUIRE(x.id == y.id && x.distance == y.distance);
        hits += x.id != 0;
        if (n % 10 == 0)
            REQUIRE(check_search(&s->many, at, d));
        // Both stores get the same changes.
        if (x.id && n % 2) {
            const lw::Position to =
                n % 8 == 1 ? somewhere(s->world, &r, 3000) : lw::position_moved(at, 1, 0, 1);
            REQUIRE(lw::objects_move(&s->many, x.id, to, still) &&
                    lw::objects_move(&s->few, x.id, to, still));
        } else if (x.id && n % 3 == 0) {
            REQUIRE(lw::objects_remove(&s->many, x.id) && lw::objects_remove(&s->few, x.id));
            LwObject gone;
            REQUIRE(!lw::objects_get(&s->many, x.id, &gone) && !lw::objects_remove(&s->many, x.id));
            REQUIRE(!lw::objects_move(&s->many, x.id, at, still));
        } else if (n % 7 == 0) {
            const uint64_t m = lw::objects_make(&s->many, 1, at, still, 1);
            REQUIRE(m && m == lw::objects_make(&s->few, 1, at, still, 1));
            LwObject made;
            REQUIRE(lw::objects_get(&s->few, m, &made) && made.kind == 1);
        }
    }
    REQUIRE(hits > 500 && s->many.loose_count > 500);
    REQUIRE(s->many.loose_count == s->few.loose_count);
    REQUIRE(!std::memcmp(s->many.loose, s->few.loose, sizeof(lw::Loose) * s->few.loose_count));
    return true;
}

bool test_save_and_restore(Setup *s) {
    static lw::Loose saved[4096];
    const uint32_t count = s->many.loose_count;
    std::memcpy(saved, s->many.loose, sizeof(lw::Loose) * count);
    uint64_t moved = 0;
    for (uint32_t i = 0; i < count && !moved; i++)
        if (!(saved[i].flags & lw::loose_removed) && !(saved[i].id >> 63))
            moved = saved[i].id;
    LwObject now, before, again;
    REQUIRE(lw::objects_get(&s->many, moved, &now));
    REQUIRE(lw::objects_restore(&s->many, nullptr, 0, 0) &&
            lw::objects_get(&s->many, moved, &before));
    REQUIRE(
        std::memcmp(&now.position, &before.position, sizeof now.position)); // back where it grew
    REQUIRE(lw::objects_restore(&s->many, saved, count, s->few.made) &&
            lw::objects_get(&s->many, moved, &again));
    REQUIRE(!std::memcmp(&now.position, &again.position, sizeof now.position));
    lw::Loose bad = saved[0];
    bad.kind_scale = 0xffff;
    REQUIRE(!lw::objects_restore(&s->many, &bad, 1, 0));
    bad.id = 0;
    REQUIRE(!lw::objects_restore(&s->many, &bad, 1, 0));
    return true;
}

// The same world elsewhere has the same objects in the same places.
bool test_far_away(Setup *near, Setup *far) {
    REQUIRE(lw::objects_restore(&near->many, nullptr, 0, 0));
    Random a, b;
    for (int n = 0; n < 500; n++) {
        const lw::Position p = somewhere(near->world, &a, 6000),
                           q = somewhere(far->world, &b, 6000);
        uint64_t x[256], y[256];
        const uint32_t count = lw::objects_near(&near->many, p, 10, x, 256);
        REQUIRE(count == lw::objects_near(&far->many, q, 10, y, 256));
    }
    return true;
}

bool test_bad_ids(Setup *s) {
    LwObject x;
    for (const uint64_t id :
         {uint64_t{0}, UINT64_MAX, uint64_t{1} << 63, uint64_t{4095}, uint64_t{1} << 40}) {
        REQUIRE(!lw::objects_get(&s->many, id, &x));
        REQUIRE(!lw::objects_remove(&s->many, id));
    }
    REQUIRE(!lw::objects_make(&s->many, 99, s->world.centre, still, 1));
    return true;
}

// Two objects equally far away: the answer must not depend on the order they are stored in.
bool test_ties(Setup *s) {
    REQUIRE(lw::objects_restore(&s->many, nullptr, 0, 0));
    lw::Position at = s->world.centre;
    lw_set_height(&at, 900); // far above everything else
    const uint64_t a = lw::objects_make(&s->many, 1, at, still, 1);
    const uint64_t b = lw::objects_make(&s->many, 1, at, still, 1);
    REQUIRE(a && b && a < b);
    const float d[3] = {1, 0, 0};
    const lw::Position from = lw::position_moved(at, -6, 0, 0);
    REQUIRE(lw::objects_ray(&s->many, from, d, 12, .1f).id == a);
    const lw::Loose turned[2] = {s->many.loose[1], s->many.loose[0]};
    REQUIRE(lw::objects_restore(&s->many, turned, 2, 2));
    REQUIRE(lw::objects_ray(&s->many, from, d, 12, .1f).id == a);
    uint64_t ids[4];
    REQUIRE(lw::objects_near(&s->many, at, 1, ids, 4) == 2 && ids[0] == a && ids[1] == b);
    return true;
}

// Something just over the border of a cell must be found from this side of it.
bool test_borders(Setup *s) {
    REQUIRE(lw::objects_restore(&s->many, nullptr, 0, 0));
    for (int axis = 0; axis < 3; axis += 2)
        for (const float side : {-1.0f, 1.0f}) {
            lw::Position from = s->world.centre;
            lw_set_height(&from, 900);
            from.local[0] = from.local[2] = 32;
            from.local[axis] = side > 0 ? 63.5f : .5f;
            lw::Position at =
                lw::position_moved(from, axis == 0 ? side : 0, 0, axis == 2 ? side : 0);
            REQUIRE(at.cell[axis] != from.cell[axis]);
            const uint64_t id = lw::objects_make(&s->many, 1, at, still, 1);
            const float up[3] = {0, 1, 0};
            REQUIRE(id && lw::objects_ray(&s->many, from, up, 2, .1f).id == id);
            uint64_t found[4];
            REQUIRE(lw::objects_near(&s->many, from, .1f, found, 4) == 1 && found[0] == id);
            REQUIRE(lw::objects_remove(&s->many, id));
        }
    return true;
}

// Cells that arrive from other threads are the same cells, with changes applied, even when the
// simulation got there first or changed something while they were being made.
bool test_background(Setup *s) {
    lw::Jobs jobs;
    REQUIRE(lw::jobs_create(&jobs, &s->arena, 4));
    lw::Objects o;
    REQUIRE(lw::objects_create(&o, &s->arena, &s->world, &s->kinds, 9, 16384, 4096, &jobs));
    REQUIRE(lw::objects_restore(&s->many, nullptr, 0, 0));
    Random r;
    const int32_t c0 = s->world.centre.cell[0];
    for (int round = 0; round < 40; round++) {
        for (int k = 0; k < 80; k++)
            lw::objects_request(&o, c0 + static_cast<int32_t>(r.next() * 40) - 20,
                                c0 + static_cast<int32_t>(r.next() * 40) - 20);
        for (int k = 0; k < 10; k++) {
            const lw::Position at = somewhere(s->world, &r, 2400);
            const float a = r.next() * 6.28f, d[3] = {std::cos(a), -.1f, std::sin(a)};
            const lw::Found x = lw::objects_ray(&o, at, d, 12, .1f),
                            y = lw::objects_ray(&s->many, at, d, 12, .1f);
            REQUIRE(x.id == y.id && x.distance == y.distance);
            if (x.id && k % 2) {
                const lw::Position to = lw::position_moved(at, 2, 0, 1);
                REQUIRE(lw::objects_move(&o, x.id, to, still) &&
                        lw::objects_move(&s->many, x.id, to, still));
            }
            lw::objects_collect(&o, 3);
        }
    }
    lw::objects_destroy(&o);
    // A cell that was loaded twice would give right answers and waste memory.
    for (uint32_t i = 0; i < o.cell_count; i++)
        for (uint32_t k = i + 1; o.cells[i].used && k < o.cell_count; k++)
            REQUIRE(!o.cells[k].used || o.cells[i].x != o.cells[k].x ||
                    o.cells[i].z != o.cells[k].z);
    int32_t cells[200][2];
    for (int k = 0; k < 200; k++) {
        cells[k][0] = c0 - 20 + k % 40;
        cells[k][1] = c0 - 20 + k / 40;
    }
    lw::objects_load_all(&o, cells, 200);
    for (const auto &c : cells) {
        REQUIRE(lw::objects_cell_loaded(&o, c[0], c[1]));
        uint32_t x = lw::objects_cell(&o, c[0], c[1]), y = lw::objects_cell(&s->many, c[0], c[1]);
        for (; x != lw::no_block && y != lw::no_block;
             x = o.blocks[x].next, y = s->many.blocks[y].next)
            REQUIRE(!std::memcmp(o.blocks[x].x, s->many.blocks[y].x, sizeof o.blocks[x].x) &&
                    o.blocks[x].alive == s->many.blocks[y].alive);
        REQUIRE(x == y);
    }
    REQUIRE(o.loose_count > 50 && o.loose_count == s->many.loose_count);
    lw::jobs_destroy(&jobs);
    return true;
}

std::atomic<bool> held;

void hold(void *, uint32_t) {
    while (held.load())
        std::this_thread::yield();
}

// Closing must wait for cells that are still being made. The workers are kept busy, so that the
// cell certainly is.
bool test_closing_waits(Setup *s) {
    lw::Jobs jobs;
    REQUIRE(lw::jobs_create(&jobs, &s->arena, 3));
    lw::Objects o;
    REQUIRE(lw::objects_create(&o, &s->arena, &s->world, &s->kinds, 9, 256, 64, &jobs));
    held.store(true);
    lw::JobGroup busy;
    for (uint32_t i = 0; i < 8; i++)
        lw::jobs_add(&jobs, lw::JobKind::background, hold, nullptr, i, &busy);
    const bool asked = lw::objects_request(&o, s->world.centre.cell[0], s->world.centre.cell[2]);
    std::atomic<bool> closed{false};
    std::thread closing([&] {
        lw::objects_destroy(&o);
        closed.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const bool early = closed.load();
    held.store(false);
    closing.join();
    lw::jobs_wait(&jobs, &busy);
    lw::jobs_destroy(&jobs);
    REQUIRE(asked && !early);
    return true;
}

bool test_rotation() {
    Random r;
    for (int n = 0; n < 1000; n++) {
        float q[4], back[4], l = 0, dot = 0;
        for (float &v : q) {
            v = r.next() - .5f;
            l += v * v;
        }
        for (float &v : q)
            v /= std::sqrt(l);
        lw::rotation_unpack(lw::rotation_pack(q), back);
        for (int i = 0; i < 4; i++)
            dot += q[i] * back[i];
        REQUIRE(std::fabs(dot) > .99999f);
    }
    return true;
}

} // namespace

int main() {
    static Setup near, far;
    if (!make(&near, 0) || !make(&far, 1600))
        return 1;
    bool ok = test_rotation();
    ok = test_cache_never_shows(&near) && ok;
    ok = test_save_and_restore(&near) && ok;
    ok = test_far_away(&near, &far) && ok;
    ok = test_ties(&near) && ok;
    ok = test_borders(&near) && ok;
    ok = test_background(&near) && ok;
    ok = test_closing_waits(&near) && ok;
    ok = test_bad_ids(&near) && ok;
    return ok ? 0 : 1;
}
