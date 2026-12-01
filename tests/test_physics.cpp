// What physics promises to a game, on a small made-up world.
#include "content/content.h"
#include "physics/physics.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr float still[4] = {0, 0, 0, 1}, dt = 1.0f / 60;
enum : uint32_t { stone, boulder, crate, bush, kinds_used };

struct Setup {
    lw::Budget ram;
    lw::Arena arena;
    lw::Jobs jobs;
    lw::World world;
    lw::Kinds kinds;
    lw::Objects o;
    lw::Physics *p = nullptr;
    lw::Position middle;

    void attend() { lw::physics_attend(p, middle); }
    void run(int ticks) {
        for (int i = 0; i < ticks; i++) {
            attend();
            lw::physics_step(p, dt);
        }
    }
    uint64_t put(uint32_t kind, float x, float y, float z, float scale = 1) {
        lw::Position at = lw::position_moved(middle, x, 0, z);
        lw_set_height(&at, lw::world_ground(&world, at) + y);
        const uint64_t id = lw::objects_make(&o, kind, at, still, scale);
        lw::physics_moved(p, id);
        return id;
    }
    LwObject get(uint64_t id) {
        LwObject x{};
        lw::objects_get(&o, id, &x);
        return x;
    }
    float above(uint64_t id) {
        const LwObject x = get(id);
        return lw_height(&x.position) - lw::world_ground(&world, x.position);
    }
    ~Setup() {
        lw::physics_destroy(p);
        lw::objects_destroy(&o);
        lw::jobs_destroy(&jobs);
        lw::arena_destroy(&arena);
    }
};

// Slope: metres down for each metre toward +x.
bool make(Setup *s, uint32_t threads, int32_t centre, float slope, float density,
          uint32_t max_loose = 4096, lw::PhysicsLimits limits = {}) {
    s->ram.limit = uint64_t{900} << 20;
    REQUIRE(lw::arena_create(&s->arena, &s->ram, "test", size_t{1} << 30));
    REQUIRE(lw::jobs_create(&s->jobs, &s->arena, threads));
    constexpr size_t cells = size_t{lw::world_texels} * lw::world_texels;
    s->world = {};
    s->world.size = 8192;
    s->world.range = 8000;
    s->world.centre.cell[0] = s->world.centre.cell[2] = centre;
    s->world.height = static_cast<uint16_t *>(lw::arena_push(&s->arena, cells * 2, 16));
    s->world.water = static_cast<uint16_t *>(lw::arena_push(&s->arena, cells * 2, 16));
    s->world.normal = static_cast<int16_t *>(lw::arena_push(&s->arena, cells * 4, 16));
    s->world.material = static_cast<uint8_t *>(lw::arena_push(&s->arena, cells * 4, 16));
    REQUIRE(s->world.height && s->world.water && s->world.normal && s->world.material);
    std::memset(s->world.normal, 0, cells * 4);
    std::memset(s->world.water, 0, cells * 2);
    std::memset(s->world.material, 128, cells * 4);
    for (size_t i = 0; i < cells; i++) {
        const float x = (static_cast<float>(i % lw::world_texels) - 2048) * 2;
        s->world.height[i] = static_cast<uint16_t>(
            std::fmin(std::fmax((4000 - x * slope) / 8000, 0.0f), 1.0f) * 65535);
    }
    s->kinds = {};
    s->kinds.count = kinds_used;
    const auto kind = [&](uint32_t k, lw::Shape shape, float size, float mass, float per_hectare) {
        lw::Kind &x = s->kinds.kinds[k];
        x.shape = shape;
        x.size[0] = x.size[1] = x.size[2] = size;
        x.mass = mass;
        x.per_hectare = per_hectare * density;
        x.radius = shape == lw::Shape::box ? size * .87f : size * .5f;
    };
    kind(stone, lw::Shape::rock, .5f, 20, 250);
    kind(boulder, lw::Shape::rock, 2, 5000, 10);
    kind(crate, lw::Shape::box, 1, 40, 0);
    kind(bush, lw::Shape::bush, 1.4f, 10, 0);
    s->kinds.kinds[bush].solid = 0;
    REQUIRE(lw::objects_create(&s->o, &s->arena, &s->world, &s->kinds, 3, 4096, max_loose));
    s->p = lw::physics_create(&s->o, &s->arena, threads == 1 ? nullptr : &s->jobs, limits);
    REQUIRE(s->p);
    s->middle = lw::position_moved(s->world.centre, 30, 0, 30);
    lw_set_height(&s->middle, lw::world_ground(&s->world, s->middle));
    s->run(1);
    return true;
}

bool test_falling_and_resting() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    const uint64_t a = s.put(crate, 0, 5, 0), b = s.put(stone, 5, 8, 0), c = s.put(bush, 9, 3, 2);
    s.run(30);
    const float fallen = 5 - s.above(a); // half a second
    REQUIRE(fallen > 1.0f && fallen < 1.4f);
    float v[3];
    REQUIRE(lw::physics_speed(s.p, a, v) && v[1] < -4);
    s.run(400);
    REQUIRE(std::fabs(s.above(a) - .5f) < .03f);
    REQUIRE(s.above(b) > .1f && s.above(b) < .3f && s.above(c) > .3f && s.above(c) < .9f);
    REQUIRE(!lw::physics_speed(s.p, a, v)); // asleep
    REQUIRE(lw::physics_stats(s.p).awake == 0 && lw::physics_stats(s.p).errors == 0);
    return true;
}

// However fast, nothing goes through the ground.
bool test_fast() {
    Setup s;
    REQUIRE(make(&s, 4, 0, .3f, 0));
    for (int i = 0; i < 60; i++) {
        const uint64_t id = s.put(stone, static_cast<float>(i % 8), 4, static_cast<float>(i / 8),
                                  .15f + static_cast<float>(i % 4) * .3f);
        const float m = s.get(id).mass, down[3] = {m * static_cast<float>(i % 5) * 4, -m * 110, 0};
        REQUIRE(lw::physics_push(s.p, id, down));
        for (int t = 0; t < 12; t++) {
            s.run(1);
            REQUIRE(s.above(id) > -.3f);
        }
    }
    s.run(300);
    for (uint32_t i = 0; i < s.o.loose_count; i++)
        REQUIRE(s.above(s.o.loose[i].id) > -.05f && s.above(s.o.loose[i].id) < 2);
    return true;
}

// A bush stops nothing, and nothing but the ground stops it.
bool test_soft() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    const uint64_t box = s.put(crate, 0, .5f, 0), falls = s.put(bush, .1f, 3, 0);
    const uint64_t lies = s.put(bush, 6, .7f, 0);
    s.run(120);
    const uint64_t onto = s.put(crate, 6, 3, 0);
    s.run(240);
    // Straight down through it, not aside.
    float aside[3];
    const lw::Position fell = s.get(onto).position;
    lw::position_between(s.middle, fell, aside);
    REQUIRE(std::fabs(aside[0] - 6) < .02f && std::fabs(aside[2]) < .02f);
    REQUIRE(s.above(falls) < .9f && s.above(onto) < .6f && s.above(lies) > .2f &&
            std::fabs(s.above(box) - .5f) < .05f);
    return true;
}

// What something gains in being struck loose, the thing that struck it loses.
bool test_momentum() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, .1f));
    uint64_t ids[64], target = 0;
    const uint32_t n = lw::objects_near(&s.o, s.middle, 60, ids, 64);
    for (uint32_t i = 0; i < n && i < 64; i++)
        if (s.get(ids[i]).kind == stone)
            target = ids[i];
    REQUIRE(target);
    lw::Position at = s.get(target).position;
    lw_move(&at, -1.2f, 0, 0);
    s.middle = at;
    s.run(1);
    const uint64_t id = lw::objects_make(&s.o, stone, at, still, 1.2f);
    lw::physics_moved(s.p, id);
    const float m = s.get(id).mass, other = s.get(target).mass, push[3] = {m * 9, m * .4f, 0};
    REQUIRE(lw::physics_push(s.p, id, push));
    float v[3] = {}, w[3] = {};
    for (int i = 0; i < 30 && !lw::objects_loose(&s.o, target, false); i++)
        s.run(1);
    s.run(1);
    REQUIRE(lw::physics_speed(s.p, id, v) && lw::physics_speed(s.p, target, w));
    REQUIRE(w[0] > 2 && v[0] < 8);
    const float total = m * v[0] + other * w[0];
    REQUIRE(total > m * 9 * .7f &&
            total < m * 9 * 1.05f); // the ground may take some, and none may appear
    return true;
}

// A boulder goes through pebbles that never moved. They do not stop it dead.
bool test_sweeping() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 12));
    const uint64_t id = s.put(boulder, -14, 1, 0);
    const float m = s.get(id).mass, push[3] = {m * 18, 0, 0};
    REQUIRE(lw::physics_push(s.p, id, push));
    float v[3] = {};
    s.run(30);
    REQUIRE(lw::physics_speed(s.p, id, v) && v[0] > 12 && s.o.loose_count > 4);
    return true;
}

bool test_stack() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    uint64_t ids[8];
    for (int i = 0; i < 8; i++)
        ids[i] = s.put(crate, 0, .5f + 1.01f * static_cast<float>(i), 0);
    s.run(600);
    for (int i = 0; i < 8; i++)
        REQUIRE(std::fabs(s.above(ids[i]) - (.5f + static_cast<float>(i))) < .1f);
    return true;
}

bool test_rolling() {
    Setup s;
    REQUIRE(make(&s, 4, 0, .5f, 0));
    const uint64_t a = s.put(stone, 0, .4f, 0);
    const lw::Position before = s.get(a).position;
    s.run(180);
    float moved[3];
    const lw::Position after = s.get(a).position;
    lw::position_between(before, after, moved);
    REQUIRE(moved[0] > 4 && moved[1] < -2 && std::fabs(moved[2]) < moved[0]);
    REQUIRE(s.above(a) > 0 && s.above(a) < 1.5f);
    return true;
}

// Something that never moved is solid, and comes loose only when struck hard enough.
bool test_waking() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 1));
    uint64_t ids[512];
    const uint32_t n = lw::objects_near(&s.o, s.middle, 40, ids, 512);
    uint64_t small = 0, big = 0;
    for (uint32_t i = 0; i < n && i < 512; i++) {
        const LwObject x = s.get(ids[i]);
        if (x.kind == stone)
            small = ids[i];
        if (x.kind == boulder)
            big = ids[i];
    }
    REQUIRE(small && big && s.o.loose_count == 0);
    s.run(60);
    REQUIRE(s.o.loose_count == 0); // nothing moves by itself
    const auto drop_on = [&](uint64_t target, uint32_t kind, float height) {
        LwObject x = s.get(target);
        lw_move(&x.position, .1f, height, 0);
        const uint64_t id = lw::objects_make(&s.o, kind, x.position, still, 1);
        lw::physics_moved(s.p, id);
        return id;
    };
    drop_on(big, stone, 4);
    s.run(120);
    REQUIRE(!lw::objects_loose(&s.o, big, false)); // a stone does not move a boulder
    drop_on(small, boulder, 4);
    s.run(120);
    REQUIRE(lw::objects_loose(&s.o, small, false)); // a boulder moves a stone
    // And what is only lying beside something stays untouched.
    REQUIRE(s.o.loose_count < 20);
    return true;
}

bool test_strength() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    const uint64_t light = s.put(crate, 0, .5f, 0), heavy = s.put(boulder, 8, .9f, 0);
    s.run(120);
    const float start = s.above(heavy);
    lw::Position high_light = s.get(light).position, high_heavy = s.get(heavy).position;
    lw_move(&high_light, 1, 1.5f, 0);
    lw_move(&high_heavy, 0, 1.5f, 0);
    for (int i = 0; i < 120; i++) {
        REQUIRE(lw::physics_hold(s.p, light, high_light, 700));
        REQUIRE(lw::physics_hold(s.p, heavy, high_heavy, 700));
        s.run(1);
    }
    float off[3];
    const lw::Position at = s.get(light).position;
    lw::position_between(at, high_light, off);
    REQUIRE(std::fabs(off[0]) < .05f && std::fabs(off[1]) < .05f && std::fabs(off[2]) < .05f);
    REQUIRE(std::fabs(s.above(heavy) - start) < .05f);
    REQUIRE(lw::objects_loose(&s.o, light, false)->flags & lw::loose_kept);
    s.run(180); // and let go, it falls
    REQUIRE(std::fabs(s.above(light) - .5f) < .05f);
    const float up[3] = {0, 240, 0};
    REQUIRE(lw::physics_push(s.p, light, up));
    s.run(20);
    REQUIRE(s.above(light) > 1);
    REQUIRE(!lw::physics_hold(s.p, 12345, high_light, 1) && !lw::physics_push(s.p, 0, up));
    return true;
}

struct Person {
    lw::Position feet;
    float v[3] = {};
    bool standing = false;
};

void walk(Setup *s, Person *w, float x, float z, int ticks, float jump = 0) {
    const float want[2] = {x, z};
    for (int i = 0; i < ticks; i++) {
        w->standing = lw::physics_walk(s->p, 0, &w->feet, w->v, want, i == 0 ? jump : 0, dt);
        lw::physics_attend(s->p, w->feet);
        lw::physics_step(s->p, dt);
    }
}

bool test_person() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    Person w;
    w.feet = lw::position_moved(s.middle, 0, 2, 0);
    walk(&s, &w, 0, 0, 120);
    REQUIRE(w.standing && std::fabs(lw_height(&w.feet) - lw_height(&s.middle)) < .06f);
    lw::Position was = w.feet;
    float moved[3];
    walk(&s, &w, 4, 0, 120);
    lw::position_between(was, w.feet, moved);
    REQUIRE(moved[0] > 7 && moved[0] < 8.1f && std::fabs(moved[2]) < .01f);
    walk(&s, &w, 0, 0, 30);
    was = w.feet;
    walk(&s, &w, 0, 0, 24, 4.6f); // a jump
    REQUIRE(!w.standing && lw_height(&w.feet) - lw_height(&was) > .8f);
    walk(&s, &w, 0, 0, 120);
    REQUIRE(w.standing);

    // A boulder stops them, and holds them up.
    was = w.feet;
    float ahead[3];
    lw::position_between(s.middle, w.feet, ahead);
    const uint64_t rock = s.put(boulder, ahead[0] + 4, .9f, ahead[2]);
    walk(&s, &w, 0, 0, 120);
    float nearest = 100;
    for (int i = 0; i < 240; i++) {
        walk(&s, &w, 4, 0, 1);
        const lw::Position r = s.get(rock).position;
        lw::position_between(r, w.feet, moved);
        nearest = std::fmin(nearest, std::sqrt(moved[0] * moved[0] + moved[2] * moved[2]));
    }
    // They may slip around it, for it is round, but never into it.
    REQUIRE(nearest > .8f && nearest < 1.6f);
    LwObject x = s.get(rock);
    w.feet = x.position;
    lw_move(&w.feet, 0, 2, 0);
    w.v[0] = w.v[1] = w.v[2] = 0;
    walk(&s, &w, 0, 0, 200);
    REQUIRE(w.standing && lw_height(&w.feet) - lw_height(&s.middle) > 1.2f);

    // They push a crate, and pass through a bush.
    w.feet = lw::position_moved(s.middle, 0, .1f, 20);
    const uint64_t box = s.put(crate, 2, .5f, 20);
    walk(&s, &w, 0, 0, 60);
    const lw::Position box_was = s.get(box).position;
    walk(&s, &w, 3, 0, 120);
    const lw::Position box_is = s.get(box).position;
    lw::position_between(box_was, box_is, moved);
    REQUIRE(moved[0] > .5f);
    w.feet = lw::position_moved(s.middle, 0, .1f, -20);
    w.v[0] = w.v[1] = w.v[2] = 0;
    s.put(bush, 2, .7f, -20);
    walk(&s, &w, 0, 0, 60);
    was = w.feet;
    walk(&s, &w, 4, 0, 90);
    lw::position_between(was, w.feet, moved);
    REQUIRE(moved[0] > 5);
    return true;
}

bool test_slopes() {
    for (const float slope : {.5f, 2.0f}) {
        Setup s;
        REQUIRE(make(&s, 1, 0, slope, 0));
        Person w;
        w.feet = lw::position_moved(s.middle, 0, .3f, 0);
        walk(&s, &w, 0, 0, 60);
        const lw::Position was = w.feet;
        walk(&s, &w, -3, 0, 120); // uphill
        float moved[3];
        lw::position_between(was, w.feet, moved);
        REQUIRE(slope < 1 ? moved[0] < -3 && moved[1] > 1.5f
                          : moved[1] < .3f); // too steep to climb
    }
    return true;
}

bool test_looking() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 0));
    const uint64_t a = s.put(crate, 4, .5f, 0), b = s.put(bush, 0, .7f, 4);
    s.run(120);
    lw::Position eye = lw::position_moved(s.middle, 0, .5f, 0);
    const float x[3] = {1, 0, 0}, z[3] = {0, 0, 1}, back[3] = {-1, 0, 0}, down[3] = {0, -1, 0};
    REQUIRE(lw::physics_look(s.p, eye, x, 6, .05f) == a &&
            lw::physics_look(s.p, eye, x, 2, .05f) == 0);
    REQUIRE(lw::physics_look(s.p, eye, z, 6, .05f) == b);
    REQUIRE(lw::physics_look(s.p, eye, back, 6, .05f) == 0 &&
            lw::physics_look(s.p, eye, down, 6, .05f) == 0);
    // Its shape counts, not a sphere around it: this passes over a corner's sphere but not its box.
    lw_move(&eye, 0, .65f, 0);
    REQUIRE(lw::physics_look(s.p, eye, x, 6, .05f) == 0);
    REQUIRE(lw::objects_ray(&s.o, eye, x, 6, .05f).id == a);
    return true;
}

// A busy scene, the same each time.
void busy(Setup *s, int from, int to) {
    for (int t = from; t < to; t++) {
        if (t % 4 == 0)
            s->put(static_cast<uint32_t>(t / 4 % 3) == 1 ? crate : stone,
                   static_cast<float>(t % 7) - 3, 6 + static_cast<float>(t % 3),
                   static_cast<float>(t % 5) - 2);
        if (t == 100)
            s->put(boulder, 0, 14, 0);
        // A heavy sweep through many that never moved, so that many come loose in one step.
        if (t % 60 == 30)
            for (int k = 0; k < 6; k++) {
                const uint64_t id = s->put(boulder, 16, 1.2f, static_cast<float>(k * 5 - 12));
                const float m = s->get(id).mass, sweep[3] = {m * -18, 0, m * 2};
                lw::physics_push(s->p, id, sweep);
            }
        s->attend();
        lw::Position hand =
            lw::position_moved(s->middle, 3, 2 + static_cast<float>(t % 50) * .05f, 0);
        lw::physics_hold(s->p, (uint64_t{1} << 63) | 3, hand, 700);
        lw::physics_step(s->p, dt);
    }
}

bool same(const Setup &a, const Setup &b) {
    REQUIRE(a.o.loose_count == b.o.loose_count);
    for (uint32_t i = 0; i < a.o.loose_count; i++) {
        lw::Loose x = a.o.loose[i], y = b.o.loose[i];
        for (int k = 0; k < 3; k++) { // ids and cells are relative to where the world sits
            x.position.cell[k] -= a.world.centre.cell[k];
            y.position.cell[k] -= b.world.centre.cell[k];
        }
        x.id = y.id = 0;
        REQUIRE(!std::memcmp(&x, &y, sizeof x));
    }
    return true;
}

bool test_the_same_anywhere_on_any_threads() {
    Setup a, b, c, d;
    REQUIRE(make(&a, 1, 0, .1f, 12) && make(&b, 2, 0, .1f, 12) && make(&c, 12, 0, .1f, 12) &&
            make(&d, 4, 1600, .1f, 12));
    for (Setup *s : {&a, &b, &c, &d})
        busy(s, 0, 300);
    uint32_t woken = 0;
    for (uint32_t i = 0; i < a.o.loose_count; i++)
        woken += !lw::objects_was_made(a.o.loose[i].id);
    REQUIRE(woken > 25);
    REQUIRE(a.o.loose_count > 100);
    REQUIRE(same(a, b) && same(a, c) && same(a, d)); // the last is 100 km away
    REQUIRE(lw::physics_stats(a.p).errors == 0);
    return true;
}

bool test_save_and_restore() {
    // Some in the middle of a sweep, when things are about to come loose.
    for (const int when : {1, 34, 38, 137, 154}) {
        Setup a, b;
        REQUIRE(make(&a, 4, 0, .1f, 12) && make(&b, 1, 0, .1f, 12));
        busy(&a, 0, when);
        const size_t size = lw::physics_save(a.p, nullptr, 0);
        std::vector<unsigned char> saved(size);
        REQUIRE(lw::physics_save(a.p, saved.data(), size) == size);
        const std::vector<lw::Loose> loose(a.o.loose, a.o.loose + a.o.loose_count);
        REQUIRE(lw::objects_restore(&b.o, loose.data(), a.o.loose_count, a.o.made));
        REQUIRE(lw::physics_restore(b.p, saved.data(), size));
        busy(&a, when, when + 100);
        busy(&b, when, when + 100);
        REQUIRE(same(a, b));
        // Damaged data is refused, and does no harm.
        for (const size_t cut : {size_t{0}, size_t{8}, size / 2, size - 1})
            REQUIRE(!lw::physics_restore(b.p, saved.data(), cut));
        saved[0] ^= 1;
        REQUIRE(!lw::physics_restore(b.p, saved.data(), size));
    }
    return true;
}

// Knocked small things go back when no one is near. What a hand moved, and what is heavy, stay.
bool test_forgetting() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 1));
    uint64_t ids[512], small[2] = {}, big = 0;
    const uint32_t n = lw::objects_near(&s.o, s.middle, 40, ids, 512);
    for (uint32_t i = 0; i < n && i < 512; i++) {
        const uint32_t kind = s.get(ids[i]).kind;
        if (kind == stone)
            (small[0] ? small[1] : small[0]) = ids[i];
        else
            big = ids[i];
    }
    REQUIRE(small[0] && small[1] && big);
    const lw::Position home = s.get(small[0]).position;
    for (const uint64_t id : {small[1], small[0], big}) { // the one that is kept comes first
        lw::Loose *l = lw::objects_loose(&s.o, id, true);
        REQUIRE(l);
        lw::physics_moved(s.p, id);
    }
    const float nudge[3] = {30, 30, 0};
    REQUIRE(lw::physics_push(s.p, small[1], nudge)); // by hand
    s.run(300);
    REQUIRE(lw::objects_loose(&s.o, small[0], false)); // someone is near: it stays
    s.middle = lw::position_moved(s.middle, 900, 0, 0);
    s.run(600);
    REQUIRE(!lw::objects_loose(&s.o, small[0], false));
    REQUIRE(lw::objects_loose(&s.o, small[1], false) && lw::objects_loose(&s.o, big, false));
    const lw::Position now = s.get(small[0]).position;
    REQUIRE(!std::memcmp(&home, &now, sizeof home));
    REQUIRE(lw::physics_stats(s.p).forgotten >= 1);
    return true;
}

// When there is no more room, things stop coming loose. Nothing else breaks.
bool test_limits() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 1, 40));
    for (int i = 0; i < 100; i++)
        s.put(stone, static_cast<float>(i % 10), 3, static_cast<float>(i / 10));
    s.run(200);
    REQUIRE(s.o.loose_count == 40);
    Setup t;
    lw::PhysicsLimits few;
    few.bodies = 150;
    REQUIRE(make(&t, 4, 0, 0, 1, 4096, few));
    for (int i = 0; i < 200; i++)
        t.put(crate, static_cast<float>(i % 10), 3, static_cast<float>(i / 10));
    t.run(100);
    const lw::PhysicsStats st = lw::physics_stats(t.p);
    REQUIRE(st.errors > 0 && st.bodies <= 150);
    Setup u;
    lw::PhysicsLimits crowded;
    crowded.pairs = 256;
    crowded.contacts = 64;
    REQUIRE(make(&u, 4, 0, 0, 0, 4096, crowded));
    for (int i = 0; i < 200; i++)
        u.put(crate, static_cast<float>(i % 5) * .5f, 1 + static_cast<float>(i / 25) * .5f,
              static_cast<float>(i / 5 % 5) * .5f);
    u.run(60);
    REQUIRE(lw::physics_stats(u.p).errors > 0);
    return true;
}

// Going away and coming back: bodies are made and let go, and nothing is lost.
bool test_travel() {
    Setup s;
    REQUIRE(make(&s, 4, 0, 0, 1));
    const uint64_t a = s.put(crate, 0, 3, 0);
    s.run(200);
    const lw::Position was = s.get(a).position, start = s.middle;
    const uint32_t bodies = lw::physics_stats(s.p).bodies;
    for (int i = 0; i < 300; i++) {
        s.middle = lw::position_moved(s.middle, 10, 0, i % 2 ? 3.0f : -2.0f);
        s.run(1);
        REQUIRE(lw::physics_stats(s.p).bodies < 4000);
    }
    s.middle = start;
    s.run(60);
    const lw::Position is = s.get(a).position;
    float moved[3];
    lw::position_between(was, is, moved);
    REQUIRE(std::fabs(moved[0]) + std::fabs(moved[1]) + std::fabs(moved[2]) < .02f);
    REQUIRE(lw::physics_stats(s.p).bodies <= bodies + 2 && lw::physics_stats(s.p).errors == 0);
    // With no one anywhere, nothing is simulated.
    lw::physics_step(s.p, dt);
    REQUIRE(lw::physics_stats(s.p).bodies == 0);
    return true;
}

// What is drawn, what is asked and what is solid are one surface.
bool test_one_ground() {
    Setup s;
    REQUIRE(make(&s, 1, 0, 0, 0));
    for (size_t i = 0; i < size_t{lw::world_texels} * lw::world_texels; i++)
        s.world.height[i] = static_cast<uint16_t>(32000 + (i * 2654435761u >> 12) % 12);
    s.middle = lw::position_moved(s.world.centre, 1000, 0, 1000); // ground that is not loaded yet
    s.run(2);
    for (int k = 0; k < 60; k++) {
        lw::Position at = lw::position_moved(s.middle, static_cast<float>(k) * .73f - 20, 0,
                                             static_cast<float>(k * 37 % 60) - 30);
        const float y = lw::world_ground(&s.world, at);
        lw_set_height(&at, y + .5f);
        Person w;
        w.feet = at;
        const float want[2] = {0, 0};
        (void)want;
        // A thin ray downward, through physics.
        const uint64_t marker = lw::objects_make(&s.o, crate, at, still, .02f);
        lw::physics_moved(s.p, marker);
        for (int i = 0; i < 90; i++)
            s.run(1);
        LwObject x = s.get(marker);
        REQUIRE(std::fabs(lw_height(&x.position) - lw::world_ground(&s.world, x.position)) < .06f);
        lw::objects_remove(&s.o, marker);
        lw::physics_moved(s.p, marker);
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    const struct {
        const char *name;
        bool (*run)();
    } tests[] = {{"falling", test_falling_and_resting},
                 {"fast", test_fast},
                 {"soft", test_soft},
                 {"momentum", test_momentum},
                 {"sweeping", test_sweeping},
                 {"stack", test_stack},
                 {"rolling", test_rolling},
                 {"waking", test_waking},
                 {"strength", test_strength},
                 {"person", test_person},
                 {"slopes", test_slopes},
                 {"looking", test_looking},
                 {"same", test_the_same_anywhere_on_any_threads},
                 {"save", test_save_and_restore},
                 {"forgetting", test_forgetting},
                 {"limits", test_limits},
                 {"travel", test_travel},
                 {"ground", test_one_ground}};
    bool ok = true;
    for (const auto &t : tests) {
        if (argc > 1 && std::strcmp(argv[1], t.name))
            continue;
        if (!t.run()) {
            std::fprintf(stderr, "test %s failed\n", t.name);
            ok = false;
        }
    }
    return ok ? 0 : 1;
}
