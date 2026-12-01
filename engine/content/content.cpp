#include "content/content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace lw {
namespace {

// One line of a text file: words separated by blanks, with comments removed.
struct Line {
    char text[512];
    char *word[16];
    uint32_t count;
};

bool next_line(FILE *f, Line *l, int *number) {
    while (std::fgets(l->text, sizeof l->text, f)) {
        ++*number;
        if (char *comment = std::strchr(l->text, '#'))
            *comment = 0;
        l->count = 0;
        for (char *p = l->text; *p && l->count < 16;) {
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
                *p++ = 0;
            if (*p)
                l->word[l->count++] = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
                p++;
        }
        if (l->count)
            return true;
    }
    return false;
}

// Reads exactly `n` numbers after the first word.
bool numbers(const Line &l, float *out, uint32_t n) {
    if (l.count != n + 1)
        return false;
    for (uint32_t i = 0; i < n; i++) {
        char *end;
        out[i] = std::strtof(l.word[i + 1], &end);
        if (*end)
            return false;
    }
    return true;
}

bool is(const Line &l, const char *key) { return !std::strcmp(l.word[0], key); }

bool complain(const char *path, int number, const Line &l) {
    std::fprintf(stderr, "%s:%d: cannot read the setting '%s'\n", path, number, l.word[0]);
    return false;
}

} // namespace

bool recipe_load(Recipe *r, const char *path) {
    FILE *f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "world: cannot open %s\n", path);
        return false;
    }
    *r = {};
    const struct {
        const char *key;
        float *to;
        uint32_t count;
    } fields[] = {{"size", &r->size, 1},   {"low", &r->low, 1},         {"range", &r->range, 1},
                  {"sea", &r->sea, 1},     {"coast", r->coast, 3},      {"plain", &r->plain, 1},
                  {"hills", r->hills, 3},  {"rise", &r->rise, 1},       {"steep", r->steep, 2},
                  {"creep", &r->creep, 1}, {"steps", r->steps, 3},      {"rough", r->rough, 2},
                  {"river", r->river, 4},  {"moisture", r->moisture, 4}};
    Line l;
    bool ok = true;
    for (int n = 0; next_line(f, &l, &n);) {
        bool good = false;
        if (is(l, "ridge"))
            good = r->range_count < max_ranges && numbers(l, r->ranges[r->range_count++], 6);
        for (const auto &field : fields)
            if (is(l, field.key))
                good = numbers(l, field.to, field.count);
        ok = (good || complain(path, n, l)) && ok;
    }
    std::fclose(f);
    const bool sane = r->size >= 256 && r->size <= 65536 && r->range > 1 && r->steps[0] >= 0 &&
                      r->steps[0] <= 500 && r->steps[1] >= 0 && r->steps[1] <= 500 &&
                      r->steps[2] >= 0 && r->steps[2] <= 500;
    if (!sane)
        std::fprintf(stderr, "%s: size, range or steps out of bounds\n", path);
    return ok && sane;
}

bool materials_load(Materials *m, const char *path) {
    FILE *f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "materials: cannot open %s\n", path);
        return false;
    }
    *m = {};
    Line l;
    bool ok = true;
    for (int n = 0; next_line(f, &l, &n);) {
        bool good = false;
        MaterialLayer *now = m->count ? &m->layers[m->count - 1] : nullptr;
        if (is(l, "layer")) {
            good = l.count == 2 && m->count < max_layers;
            if (good) {
                // With no rules, a layer covers everything.
                constexpr float always[4] = {-2e9f, -1e9f, 0, 0};
                now = &m->layers[m->count++];
                now->low[3] = 1;
                for (float *ramp : {now->wet, now->height, now->slope, now->river})
                    std::memcpy(ramp, always, sizeof always);
                now->wet[3] = 0.4f;
                now->height[3] = 0.5f;
            }
        } else if (now) {
            static constexpr const char *kinds[6] = {"patches", "wide",    "clumps",
                                                     "strata",  "pebbles", "crags"};
            float v[6];
            if (is(l, "color")) {
                good = numbers(l, v, 6);
                if (good) {
                    std::memcpy(now->low, v, 12);
                    std::memcpy(now->high, v + 3, 12);
                }
            } else if (is(l, "noise") && l.count == 2) {
                for (int k = 0; k < 6; k++)
                    if (!std::strcmp(l.word[1], kinds[k])) {
                        now->high[3] = static_cast<float>(k);
                        good = true;
                    }
            } else if (is(l, "cover"))
                good = numbers(l, &now->low[3], 1);
            else if (is(l, "bumps"))
                good = numbers(l, &now->wet[3], 1);
            else if (is(l, "detail"))
                good = numbers(l, &now->height[3], 1);
            else if (is(l, "wet"))
                good = numbers(l, now->wet, 3) && now->wet[0] != now->wet[1];
            else if (is(l, "height"))
                good = numbers(l, now->height, 3) && now->height[0] != now->height[1];
            else if (is(l, "slope"))
                good = numbers(l, now->slope, 3) && now->slope[0] != now->slope[1];
            else if (is(l, "river"))
                good = numbers(l, now->river, 3) && now->river[0] != now->river[1];
        }
        ok = (good || complain(path, n, l)) && ok;
    }
    std::fclose(f);
    if (!m->count)
        std::fprintf(stderr, "%s: needs at least one layer\n", path);
    return ok && m->count;
}

bool kinds_load(Kinds *k, const char *path) {
    *k = {};
    FILE *f = std::fopen(path, "r");
    if (!f)
        return true;
    static constexpr const char *shapes[shape_count] = {"rock", "box", "log", "bush"};
    Line l;
    bool ok = true;
    for (int n = 0; next_line(f, &l, &n);) {
        bool good = false;
        Kind *now = k->count ? &k->kinds[k->count - 1] : nullptr;
        if (is(l, "object")) {
            good =
                l.count == 2 && k->count < max_kinds && std::strlen(l.word[1]) < sizeof now->name;
            if (good) {
                now = &k->kinds[k->count++];
                std::strcpy(now->name, l.word[1]);
            }
        } else if (now) {
            if (is(l, "shape") && l.count == 2) {
                for (uint32_t s = 0; s < shape_count; s++)
                    if (!std::strcmp(l.word[1], shapes[s])) {
                        now->shape = static_cast<Shape>(s);
                        good = true;
                    }
            } else if (is(l, "size"))
                good = numbers(l, now->size, 3) && now->size[0] > 0 && now->size[1] > 0 &&
                       now->size[2] > 0;
            else if (is(l, "mass"))
                good = numbers(l, &now->mass, 1) && now->mass > 0;
            else if (is(l, "color"))
                good = numbers(l, now->color[0], 6);
            else if (is(l, "per_hectare"))
                good = numbers(l, &now->per_hectare, 1) && now->per_hectare >= 0 &&
                       now->per_hectare < 10000;
            else if (is(l, "wet"))
                good = numbers(l, now->wet, 2) && now->wet[0] != now->wet[1];
            else if (is(l, "height"))
                good = numbers(l, now->height, 2) && now->height[0] != now->height[1];
            else if (is(l, "slope"))
                good = numbers(l, now->slope, 2) && now->slope[0] != now->slope[1];
            else if (is(l, "scale"))
                good = numbers(l, now->scale, 2) && now->scale[0] > 0 &&
                       now->scale[1] >= now->scale[0] && now->scale[1] < 15;
            else if (is(l, "solid"))
                good = numbers(l, &now->solid, 1);
            else if (is(l, "friction"))
                good = numbers(l, &now->friction, 1) && now->friction >= 0;
            else if (is(l, "bounce"))
                good = numbers(l, &now->bounce, 1) && now->bounce >= 0 && now->bounce <= 1;
            else if (is(l, "sink"))
                good = numbers(l, &now->sink, 1);
        }
        ok = (good || complain(path, n, l)) && ok;
    }
    std::fclose(f);
    for (uint32_t i = 0; i < k->count; i++) {
        Kind &kind = k->kinds[i];
        const float *s = kind.size;
        // Round things reach half their longest side, and boxes their corner.
        kind.radius = kind.shape == Shape::box || kind.shape == Shape::log
                          ? .5f * std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2])
                          : .5f * std::max(s[0], std::max(s[1], s[2]));
    }
    return ok;
}

bool content_load(Content *c, Arena *a, const char *game, uint32_t seed, const char *cache,
                  Jobs *jobs, const int32_t world_at[2]) {
    char path[1024], kinds_path[1024];
    std::snprintf(path, sizeof path, "%s/world.txt", game);
    if (!recipe_load(&c->recipe, path))
        return false;
    std::snprintf(path, sizeof path, "%s/materials.txt", game);
    if (!materials_load(&c->materials, path))
        return false;
    std::snprintf(path, sizeof path, "%s/world-%016llx.lww", cache,
                  static_cast<unsigned long long>(world_key(c->recipe, seed)));
    auto finish = [&] {
        if (world_at) {
            c->world.centre.cell[0] = world_at[0];
            c->world.centre.cell[2] = world_at[1];
        }
        // 48 MB for 2 million objects, and 4 MB for the changes to 65,536 of them.
        constexpr uint32_t blocks = 65536, loose = 65536;
        if (objects_create(&c->objects, a, &c->world, &c->kinds, seed, blocks, loose, jobs))
            return true;
        std::fprintf(stderr, "objects: not enough memory under the RAM limit\n");
        return false;
    };
    std::snprintf(kinds_path, sizeof kinds_path, "%s/objects.txt", game);
    if (!kinds_load(&c->kinds, kinds_path))
        return false;
    if (world_load(&c->world, a, path, c->recipe, seed))
        return finish();
    std::fprintf(stderr, "world: generating, this takes a while the first time\n");
    if (!world_generate(&c->world, a, c->recipe, seed, nullptr, jobs)) {
        std::fprintf(stderr, "world: not enough memory under the RAM limit\n");
        return false;
    }
    if (!world_save(&c->world, path, c->recipe, seed))
        std::fprintf(stderr, "world: cannot write %s, so it will be generated again\n", path);
    return finish();
}

} // namespace lw
