#include "world/world.h"
#include "core/parallel.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace lw {
namespace {

constexpr uint32_t file_version = 2;
constexpr float no_water = -1e9f;
constexpr float river_area = 4e5f; // a river starts here, in square metres

float lerp(float a, float b, float t) { return a + (b - a) * t; }
float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

uint32_t hash(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 0x8da6b343u ^ static_cast<uint32_t>(y) * 0xd8163841u ^
                 seed * 0xcb1ab31fu;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return h ^ (h >> 15);
}

// Gradient noise in about [-1, 1].
float noise(float x, float y, uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float tx = x - fx, ty = y - fy;
    auto corner = [&](int cx, int cy) {
        static constexpr float g[8][2] = {{1, 0},        {0, 1},        {-1, 0},
                                          {0, -1},       {.71f, .71f},  {-.71f, .71f},
                                          {.71f, -.71f}, {-.71f, -.71f}};
        const float *v = g[hash(ix + cx, iy + cy, seed) & 7];
        return v[0] * (tx - static_cast<float>(cx)) + v[1] * (ty - static_cast<float>(cy));
    };
    const float u = tx * tx * tx * (tx * (tx * 6 - 15) + 10);
    const float v = ty * ty * ty * (ty * (ty * 6 - 15) + 10);
    return 1.5f * lerp(lerp(corner(0, 0), corner(1, 0), u), lerp(corner(0, 1), corner(1, 1), u), v);
}

float fbm(float x, float y, uint32_t seed, int octaves) {
    float sum = 0, amp = 0.5f;
    for (int i = 0; i < octaves; i++, amp *= 0.5f, x = x * 2.03f + 17.1f, y = y * 2.03f + 9.7f)
        sum += amp * noise(x, y, seed + static_cast<uint32_t>(i));
    return sum;
}

struct Grid {
    uint32_t n;
    float cell;
    float *height, *uplift, *talus, *area, *filled;
    uint32_t *receiver, *order, *heap;
    uint8_t *seen;
};

bool grid_push(Grid *g, Arena *a, uint32_t n) {
    const size_t cells = size_t{n} * n;
    auto floats = [&] { return static_cast<float *>(arena_push(a, cells * 4, 16)); };
    auto ints = [&] { return static_cast<uint32_t *>(arena_push(a, cells * 4, 16)); };
    *g = {n,
          world_size / static_cast<float>(n),
          floats(),
          floats(),
          floats(),
          floats(),
          floats(),
          ints(),
          ints(),
          ints(),
          static_cast<uint8_t *>(arena_push(a, cells, 16))};
    return g->height && g->uplift && g->talus && g->area && g->filled && g->receiver && g->order &&
           g->heap && g->seen;
}

// How fast the land rises, 0 in the sea; and how steep it can stand.
void grid_shape(Grid *g, uint32_t seed) {
    parallel_for(g->n, [=](uint32_t y) {
        for (uint32_t x = 0; x < g->n; x++) {
            const float u = (static_cast<float>(x) + .5f) / static_cast<float>(g->n) * 2 - 1;
            const float v = (static_cast<float>(y) + .5f) / static_cast<float>(g->n) * 2 - 1;
            const float wx = u + .18f * fbm(u * 2.1f, v * 2.1f, seed + 50, 5);
            const float wy = v + .18f * fbm(u * 2.1f + 31, v * 2.1f, seed + 60, 5);
            const float r = std::sqrt(wx * wx + wy * wy);
            const float land = .80f - r + .22f * fbm(u * 3, v * 3, seed + 70, 6);
            const float edge = std::max(std::fabs(u), std::fabs(v));
            const float inside = land - smooth(.88f, .98f, edge);
            const float range =
                std::fabs(wx * .75f + wy * .66f + .25f * fbm(wx * 1.7f, wy * 1.7f, seed + 80, 4));
            const float mountain = std::exp(-range * range * 9) * smooth(.05f, .4f, land);
            const float hills = .5f + .5f * fbm(wx * 4, wy * 4, seed + 90, 4);
            const uint32_t i = y * g->n + x;
            g->uplift[i] = inside <= 0
                               ? 0.0f
                               : smooth(0, .12f, inside) *
                                     (.012f + .10f * hills * hills * hills + 1.0f * mountain);
            const float crumble =
                static_cast<float>(hash(static_cast<int>(x), static_cast<int>(y), seed) & 255) /
                255;
            g->talus[i] = (.62f + .65f * smooth(-.3f, .5f, fbm(wx * 7, wy * 7, seed + 100, 4))) *
                          (.7f + .6f * crumble);
        }
    });
}

bool is_outlet(const Grid *g, uint32_t i) {
    const uint32_t x = i % g->n, y = i / g->n;
    return g->uplift[i] <= 0 || x == 0 || y == 0 || x == g->n - 1 || y == g->n - 1;
}

// Priority flood from the sea inland. Cells come out in an order where every receiver
// precedes what drains into it, and depressions drain over their lowest rim.
void grid_drain(Grid *g) {
    const uint32_t cells = g->n * g->n;
    uint32_t heaped = 0, popped = 0;
    auto less = [g](uint32_t a, uint32_t b) {
        return g->filled[a] < g->filled[b] || (g->filled[a] == g->filled[b] && a < b);
    };
    auto above = [&](uint32_t a, uint32_t b) { return less(b, a); };
    for (uint32_t i = 0; i < cells; i++) {
        g->seen[i] = is_outlet(g, i);
        g->receiver[i] = i;
        g->filled[i] = g->height[i];
        if (g->seen[i])
            g->heap[heaped++] = i;
    }
    std::make_heap(g->heap, g->heap + heaped, above);
    while (heaped) {
        std::pop_heap(g->heap, g->heap + heaped, above);
        const uint32_t i = g->heap[--heaped];
        g->order[popped++] = i;
        const int x = static_cast<int>(i % g->n), y = static_cast<int>(i / g->n);
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                const int nx = x + dx, ny = y + dy, n = static_cast<int>(g->n);
                if (nx < 0 || ny < 0 || nx >= n || ny >= n)
                    continue;
                const auto j = static_cast<uint32_t>(ny * n + nx);
                if (!g->seen[j]) {
                    g->seen[j] = 1;
                    g->receiver[j] = i;
                    g->filled[j] = std::max(g->height[j], std::nextafter(g->filled[i], 1e9f));
                    g->heap[heaped++] = j;
                    std::push_heap(g->heap, g->heap + heaped, above);
                } else if (g->seen[j] == 1 && j != i && g->receiver[j] != j &&
                           g->filled[i] < g->filled[j]) {
                    // Still queued: prefer a steeper way down than the one that found it.
                    const uint32_t r = g->receiver[j];
                    const float rx = static_cast<float>(static_cast<int>(r % g->n) - nx);
                    const float ry = static_cast<float>(static_cast<int>(r / g->n) - ny);
                    const float here = (g->filled[j] - g->filled[i]) /
                                       std::sqrt(static_cast<float>(dx * dx + dy * dy));
                    const float there =
                        (g->filled[j] - g->filled[r]) / std::sqrt(rx * rx + ry * ry);
                    // A little chance, so valleys do not follow the grid's eight directions.
                    const float luck =
                        .72f + .56f *
                                   static_cast<float>(
                                       hash(static_cast<int>(j), static_cast<int>(i), 7) & 255) /
                                   255;
                    if (here * luck > there)
                        g->receiver[j] = i;
                }
            }
        g->seen[i] = 2;
    }
    for (uint32_t i = 0; i < cells; i++)
        g->area[i] = g->cell * g->cell;
    for (uint32_t k = cells; k-- > 0;) {
        const uint32_t i = g->order[k];
        if (g->receiver[i] != i)
            g->area[g->receiver[i]] += g->area[i];
    }
}

float drop_length(const Grid *g, uint32_t i) {
    const uint32_t r = g->receiver[i];
    return g->cell * ((i % g->n != r % g->n && i / g->n != r / g->n) ? 1.41421356f : 1.0f);
}

// Soil creep: rounds ridges and slopes, and leaves the river beds alone.
void grid_creep(Grid *g) {
    const uint32_t n = g->n;
    parallel_for(n, [=](uint32_t y) {
        for (uint32_t x = 0; x < n; x++) {
            const uint32_t i = y * n + x;
            g->filled[i] = g->height[i];
            if (x == 0 || y == 0 || x == n - 1 || y == n - 1 || g->uplift[i] <= 0)
                continue;
            const float *h = g->height + i;
            const float mean = (h[-1] + h[1] + *(h - n) + h[n]) / 6 +
                               (*(h - n - 1) + *(h - n + 1) + h[n - 1] + h[n + 1]) / 12;
            g->filled[i] = lerp(*h, mean, .45f / (1 + g->area[i] / 60000));
        }
    });
    std::memcpy(g->height, g->filled, size_t{n} * n * 4);
}

// Implicit stream-power erosion (Braun and Willett): stable for any step.
void grid_erode(Grid *g, int steps) {
    constexpr float k = 0.5f, rise = 165.0f * k;
    for (int s = 0; s < steps; s++) {
        grid_drain(g);
        for (uint32_t c = 0; c < g->n * g->n; c++) {
            const uint32_t i = g->order[c], r = g->receiver[i];
            if (r == i) {
                g->height[i] = lerp(g->height[i], -60.0f, .05f);
                continue;
            }
            const float base = std::max(g->height[r], -2.0f), d = drop_length(g, i);
            const float f = k * std::sqrt(g->area[i]) / d;
            const float h = (g->height[i] + rise * g->uplift[i] + f * base) / (1 + f);
            g->height[i] = std::clamp(h, base + 1e-3f, base + g->talus[i] * d);
        }
        grid_creep(g);
    }
}

float cubic(float a, float b, float c, float d, float t) {
    return b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

// x and y in cells, where a cell's value sits at its centre.
float sample(const float *v, uint32_t n, float x, float y) {
    x -= .5f;
    y -= .5f;
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    auto at = [&](int cx, int cy) {
        const int m = static_cast<int>(n) - 1;
        return v[std::clamp(cy, 0, m) * static_cast<int>(n) + std::clamp(cx, 0, m)];
    };
    float row[4];
    for (int j = 0; j < 4; j++)
        row[j] = cubic(at(ix - 1, iy + j - 1), at(ix, iy + j - 1), at(ix + 1, iy + j - 1),
                       at(ix + 2, iy + j - 1), x - static_cast<float>(ix));
    return cubic(row[0], row[1], row[2], row[3], y - static_cast<float>(iy));
}

void grid_refine(Grid *to, const Grid *from, uint32_t seed) {
    const float scale = static_cast<float>(from->n) / static_cast<float>(to->n);
    parallel_for(to->n, [=](uint32_t y) {
        for (uint32_t x = 0; x < to->n; x++) {
            const float fx = static_cast<float>(x) + .5f, fy = static_cast<float>(y) + .5f;
            to->height[y * to->n + x] = sample(from->height, from->n, fx * scale, fy * scale) +
                                        to->cell * .12f * noise(fx * .37f, fy * .37f, seed);
        }
    });
}

struct Fine {
    float *height, *water, *bank; // bank: distance to the nearest river edge, metres
};

// Stamps one piece of river. Each texel keeps the river it is deepest inside.
void carve(Fine *f, float ax, float ay, float az, float bx, float by, float bz, float half) {
    constexpr float texel = world_size / world_texels;
    constexpr int n = world_texels;
    const float reach = half * 5 + 60;
    const int x0 = std::max(0, static_cast<int>((std::min(ax, bx) - reach) / texel));
    const int x1 = std::min(n - 1, static_cast<int>((std::max(ax, bx) + reach) / texel));
    const int y0 = std::max(0, static_cast<int>((std::min(ay, by) - reach) / texel));
    const int y1 = std::min(n - 1, static_cast<int>((std::max(ay, by) + reach) / texel));
    const float dx = bx - ax, dy = by - ay, len2 = std::max(dx * dx + dy * dy, 1e-3f);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const float px = (static_cast<float>(x) + .5f) * texel - ax;
            const float py = (static_cast<float>(y) + .5f) * texel - ay;
            const float t = std::clamp((px * dx + py * dy) / len2, 0.0f, 1.0f);
            const float ex = px - dx * t, ey = py - dy * t;
            const float d = std::sqrt(ex * ex + ey * ey) - half;
            if (d > reach - half)
                continue;
            const int i = y * n + x;
            const float level = lerp(az, bz, t);
            const float out = std::max(d, 0.0f);
            const float cap =
                level + .5f + .05f * out + out * out * 24 / ((reach - half) * (reach - half)) * 3;
            f->height[i] = lerp(std::min(f->height[i], cap), f->height[i],
                                smooth(.45f, 1, d / (reach - half)));
            if (d < f->bank[i]) {
                f->bank[i] = d;
                if (d < 14)
                    f->water[i] = level;
            }
        }
}

uint16_t pack_height(float h) {
    return static_cast<uint16_t>(std::clamp((h - world_low) / world_range, 0.0f, 1.0f) * 65535 +
                                 .5f);
}

uint8_t pack_unit(float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255 + .5f); }

bool push_fields(World *w, Arena *a) {
    const size_t cells = size_t{world_texels} * world_texels;
    *w = {};
    w->height = static_cast<uint16_t *>(arena_push(a, cells * 2, 16));
    w->water = static_cast<uint16_t *>(arena_push(a, cells * 2, 16));
    w->normal = static_cast<int16_t *>(arena_push(a, cells * 4, 16));
    w->material = static_cast<uint8_t *>(arena_push(a, cells * 4, 16));
    return w->height && w->water && w->normal && w->material;
}

// How much of the sky a coarse cell sees, from its horizon in eight directions.
void sky_visibility(const Grid *g, float *out) {
    parallel_for(g->n, [=](uint32_t y) {
        static constexpr int dir[8][2] = {{1, 0},  {1, 1},   {0, 1},  {-1, 1},
                                          {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
        for (uint32_t x = 0; x < g->n; x++) {
            float open = 0;
            for (const int *d : dir) {
                float horizon = 0;
                const float step =
                    g->cell * std::sqrt(static_cast<float>(d[0] * d[0] + d[1] * d[1]));
                for (int s = 1; s <= 64; s += 1 + s / 6) {
                    const int px = static_cast<int>(x) + d[0] * s,
                              py = static_cast<int>(y) + d[1] * s;
                    if (px < 0 || py < 0 || px >= static_cast<int>(g->n) ||
                        py >= static_cast<int>(g->n))
                        break;
                    horizon = std::max(
                        horizon,
                        (g->height[static_cast<uint32_t>(py) * g->n + static_cast<uint32_t>(px)] -
                         g->height[y * g->n + x]) /
                            (step * static_cast<float>(s)));
                }
                open += 1 - horizon / std::sqrt(1 + horizon * horizon);
            }
            out[y * g->n + x] = open / 8;
        }
    });
}

// Smooths the grid's eight directions out of the river paths.
void smooth_paths(const Grid *g, float *px, float *py, uint32_t *donor, uint32_t seed) {
    const uint32_t cells = g->n * g->n;
    for (uint32_t i = 0; i < cells; i++) {
        const float x = static_cast<float>(i % g->n), y = static_cast<float>(i / g->n);
        px[i] = (x + .5f + .35f * noise(x * .31f, y * .31f, seed)) * g->cell;
        py[i] = (y + .5f + .35f * noise(x * .31f + 77, y * .31f, seed)) * g->cell;
        donor[i] = UINT32_MAX;
    }
    for (uint32_t i = 0; i < cells; i++) {
        const uint32_t r = g->receiver[i];
        if (r != i && (donor[r] == UINT32_MAX || g->area[i] > g->area[donor[r]]))
            donor[r] = i;
    }
    for (int pass = 0; pass < 4; pass++)
        for (uint32_t k = cells; k-- > 0;) {
            const uint32_t i = g->order[k], r = g->receiver[i], d = donor[i];
            if (r == i || d == UINT32_MAX || g->area[i] < river_area)
                continue;
            px[i] = .5f * px[i] + .25f * (px[r] + px[d]);
            py[i] = .5f * py[i] + .25f * (py[r] + py[d]);
        }
}

void choose_spawn(World *w, const Grid *g, const float *px, const float *py,
                  const uint32_t *donor) {
    float best = -1;
    for (uint32_t i = 0; i < g->n * g->n; i++) {
        if (g->area[i] < 3e6f || g->area[i] > 2e7f || g->height[i] < 25 || g->height[i] > 220 ||
            donor[i] == UINT32_MAX)
            continue;
        uint32_t up = i;
        for (int s = 0; s < 90 && donor[up] != UINT32_MAX; s++)
            up = donor[up];
        const float relief = g->height[up] - g->height[i];
        if (relief > best) {
            best = relief;
            w->spawn[0] = px[i] - world_size / 2;
            w->spawn[2] = py[i] - world_size / 2;
            w->spawn_yaw = std::atan2(px[up] - px[i], -(py[up] - py[i]));
        }
    }
    w->spawn[1] = world_ground(w, w->spawn[0], w->spawn[2]) + 45;
}

float bilinear(const uint16_t *v, float x, float z) {
    constexpr int m = world_texels - 1;
    const float fx = (x / world_size + .5f) * world_texels - .5f;
    const float fz = (z / world_size + .5f) * world_texels - .5f;
    const float gx = std::floor(fx), gz = std::floor(fz);
    auto at = [&](int cx, int cz) {
        return static_cast<float>(v[std::clamp(static_cast<int>(gz) + cz, 0, m) * (m + 1) +
                                    std::clamp(static_cast<int>(gx) + cx, 0, m)]);
    };
    const float h =
        lerp(lerp(at(0, 0), at(1, 0), fx - gx), lerp(at(0, 1), at(1, 1), fx - gx), fz - gz);
    return world_low + h / 65535 * world_range;
}

struct Header {
    char magic[4];
    uint32_t version, seed, texels;
    float spawn[3], yaw;
};

template <typename F> bool each_field(F f, const World *w) {
    const size_t cells = size_t{world_texels} * world_texels;
    return f(w->height, cells * 2) && f(w->water, cells * 2) && f(w->normal, cells * 4) &&
           f(w->material, cells * 4);
}

} // namespace

float world_ground(const World *w, float x, float z) { return bilinear(w->height, x, z); }
float world_water(const World *w, float x, float z) { return bilinear(w->water, x, z); }

bool world_generate(World *w, Arena *a, uint32_t seed, Drainage *drainage) {
    if (!push_fields(w, a))
        return false;
    const size_t scratch = a->used;
    Grid g[3];
    static constexpr int steps[3] = {90, 40, 22};
    for (int level = 0; level < 3; level++) {
        if (!grid_push(&g[level], a, coarse_texels >> (2 - level)))
            return false;
        grid_shape(&g[level], seed);
        if (level == 0)
            for (uint32_t i = 0; i < g[0].n * g[0].n; i++)
                g[0].height[i] = g[0].uplift[i] > 0
                                     ? 5 + 10 * fbm(static_cast<float>(i % g[0].n) * .05f,
                                                    static_cast<float>(i / g[0].n) * .05f, seed, 4)
                                     : -60;
        else
            grid_refine(&g[level], &g[level - 1], seed + 200);
        grid_erode(&g[level], steps[level]);
    }
    Grid &c = g[2];
    grid_drain(&c);
    std::memcpy(c.height, c.filled, size_t{c.n} * c.n * 4); // depressions hold water to their rim

    const size_t cells = size_t{world_texels} * world_texels, coarse = size_t{c.n} * c.n;
    auto floats = [&](size_t n) { return static_cast<float *>(arena_push(a, n * 4, 16)); };
    Fine f{floats(cells), floats(cells), floats(cells)};
    float *px = floats(coarse), *py = floats(coarse), *open = floats(coarse),
          *logarea = floats(coarse);
    auto *donor = static_cast<uint32_t *>(arena_push(a, coarse * 4, 16));
    if (!f.height || !f.water || !f.bank || !px || !py || !open || !logarea || !donor)
        return false;
    parallel_for(world_texels, [&](uint32_t y) {
        constexpr float s = static_cast<float>(coarse_texels) / world_texels;
        for (uint32_t x = 0; x < world_texels; x++) {
            const float fx = static_cast<float>(x) + .5f, fy = static_cast<float>(y) + .5f;
            const float h = sample(c.height, c.n, fx * s, fy * s);
            const float e = std::fabs(sample(c.height, c.n, fx * s + 1, fy * s) - h) +
                            std::fabs(sample(c.height, c.n, fx * s, fy * s + 1) - h);
            const float rough = std::min(e / c.cell, 1.4f);
            const size_t i = size_t{y} * world_texels + x;
            f.height[i] = h + (.6f + 13 * rough) * fbm(fx * .035f, fy * .035f, seed + 300, 5);
            f.water[i] = no_water;
            f.bank[i] = 1e6f;
        }
    });
    smooth_paths(&c, px, py, donor, seed + 400);
    for (uint32_t k = static_cast<uint32_t>(coarse); k-- > 0;) {
        const uint32_t i = c.order[k], r = c.receiver[i];
        if (r == i || c.area[i] < river_area)
            continue;
        const float half = 1.6f + .0021f * std::sqrt(c.area[i]);
        carve(&f, px[i], py[i], std::max(c.height[i] - 1, 0.0f), px[r], py[r],
              std::max(c.height[r] - 1, 0.0f), half);
    }
    sky_visibility(&c, open);
    for (size_t i = 0; i < coarse; i++)
        logarea[i] = std::log2(c.area[i]);
    parallel_for(world_texels, [&](uint32_t y) {
        constexpr float s = static_cast<float>(coarse_texels) / world_texels;
        for (uint32_t x = 0; x < world_texels; x++) {
            const size_t i = size_t{y} * world_texels + x;
            float &h = f.height[i], &water = f.water[i];
            if (f.bank[i] < 0)
                h = water - std::min(.6f - f.bank[i] * .22f, 4.0f); // the bed
            else if (f.bank[i] < 14)
                h = std::max(h, water + std::min(.15f + f.bank[i] * .06f, .8f)); // the bank
            if (water < 0)
                water = h < 0 ? 0.0f : std::min(h - 12, 0.0f);
            w->height[i] = pack_height(h);
            w->water[i] = pack_height(water);
            const float fx = (static_cast<float>(x) + .5f) * s,
                        fy = (static_cast<float>(y) + .5f) * s;
            uint8_t *m = w->material + i * 4;
            const float flow = sample(logarea, c.n, fx, fy);
            const float wet = std::exp(-std::max(f.bank[i], 0.0f) / 45);
            m[0] = pack_unit((flow - 8) / 20);
            m[1] = pack_unit(.40f + .024f * (flow - 8) + .5f * wet +
                             .28f * fbm(fx * .02f, fy * .02f, seed + 500, 4));
            m[2] = pack_unit(sample(open, c.n, fx, fy));
            m[3] = pack_unit(wet);
        }
    });
    parallel_for(world_texels, [&](uint32_t y) {
        constexpr uint32_t m = world_texels - 1;
        for (uint32_t x = 0; x < world_texels; x++) {
            auto at = [&](uint32_t cx, uint32_t cy) {
                return f.height[size_t{cy} * world_texels + cx];
            };
            constexpr float run = 2 * world_size / world_texels;
            const float nx = at(x ? x - 1 : 0, y) - at(std::min(x + 1, m), y);
            const float nz = at(x, y ? y - 1 : 0) - at(x, std::min(y + 1, m));
            const float inv = 32767 / std::sqrt(nx * nx + nz * nz + run * run);
            int16_t *n = w->normal + (size_t{y} * world_texels + x) * 2;
            n[0] = static_cast<int16_t>(nx * inv);
            n[1] = static_cast<int16_t>(nz * inv);
        }
    });
    choose_spawn(w, &c, px, py, donor);
    if (drainage)
        *drainage = {c.height, c.area, c.receiver}; // keeps the scratch alive
    else
        arena_rewind(a, scratch);
    return true;
}

bool world_save(const World *w, const char *path, uint32_t seed) {
    FILE *file = std::fopen(path, "wb");
    if (!file)
        return false;
    Header h{{'L', 'W', 'W', '1'},
             file_version,
             seed,
             world_texels,
             {w->spawn[0], w->spawn[1], w->spawn[2]},
             w->spawn_yaw};
    bool ok =
        std::fwrite(&h, sizeof h, 1, file) == 1 &&
        each_field([&](const void *p, size_t n) { return std::fwrite(p, 1, n, file) == n; }, w);
    ok = std::fclose(file) == 0 && ok;
    if (!ok)
        std::remove(path);
    return ok;
}

bool world_load(World *w, Arena *a, const char *path, uint32_t seed) {
    FILE *file = std::fopen(path, "rb");
    if (!file)
        return false;
    const size_t mark = a->used;
    Header h{};
    const bool ok =
        std::fread(&h, sizeof h, 1, file) == 1 && !std::memcmp(h.magic, "LWW1", 4) &&
        h.version == file_version && h.seed == seed && h.texels == world_texels &&
        push_fields(w, a) &&
        each_field([&](void *p, size_t n) { return std::fread(p, 1, n, file) == n; }, w);
    std::fclose(file);
    if (!ok) {
        arena_rewind(a, mark);
        return false;
    }
    std::memcpy(w->spawn, h.spawn, sizeof h.spawn);
    w->spawn_yaw = h.yaw;
    return true;
}

} // namespace lw
