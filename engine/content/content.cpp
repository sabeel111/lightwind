#include "content/content.h"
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

bool content_load(Content *c, Arena *a, const char *game, uint32_t seed, const char *cache) {
    char path[1024];
    std::snprintf(path, sizeof path, "%s/world.txt", game);
    if (!recipe_load(&c->recipe, path))
        return false;
    std::snprintf(path, sizeof path, "%s/materials.txt", game);
    if (!materials_load(&c->materials, path))
        return false;
    std::snprintf(path, sizeof path, "%s/world-%016llx.lww", cache,
                  static_cast<unsigned long long>(world_key(c->recipe, seed)));
    if (world_load(&c->world, a, path, c->recipe, seed))
        return true;
    std::fprintf(stderr, "world: generating, this takes a while the first time\n");
    if (!world_generate(&c->world, a, c->recipe, seed, nullptr)) {
        std::fprintf(stderr, "world: not enough memory under the RAM limit\n");
        return false;
    }
    if (!world_save(&c->world, path, c->recipe, seed))
        std::fprintf(stderr, "world: cannot write %s, so it will be generated again\n", path);
    return true;
}

} // namespace lw
