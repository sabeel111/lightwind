#include "objects/objects.h"
#include <algorithm>
#include <cstring>
#include <new>

namespace lw {
namespace {

constexpr uint32_t none = UINT32_MAX;
constexpr uint32_t slot_bits = 12, cell_bits = 24, max_slots = 1u << slot_bits;
constexpr uint64_t made_bit = uint64_t{1} << 63;

uint64_t make_id(int32_t x, int32_t z, uint32_t slot) {
    constexpr uint32_t mask = (1u << cell_bits) - 1;
    // One more than the slot, so that no id is 0.
    return (uint64_t{static_cast<uint32_t>(x) & mask} << (slot_bits + cell_bits)) |
           (uint64_t{static_cast<uint32_t>(z) & mask} << slot_bits) | (slot + 1);
}

int32_t sign_extend(uint64_t v) {
    return static_cast<int32_t>(static_cast<uint32_t>(v) << (32 - cell_bits)) >> (32 - cell_bits);
}
int32_t id_x(uint64_t id) { return sign_extend(id >> (slot_bits + cell_bits)); }
int32_t id_z(uint64_t id) { return sign_extend(id >> slot_bits); }

uint32_t mix(uint32_t h) {
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}

uint32_t cell_hash(int32_t x, int32_t z) {
    return mix(static_cast<uint32_t>(x) * 0x9e3779b9u ^
               mix(static_cast<uint32_t>(z) + 0x7f4a7c15u));
}

struct Random {
    uint32_t state;
    float next() {
        state = state * 747796405u + 2891336453u;
        return static_cast<float>(mix(state) >> 8) * (1.0f / 16777216);
    }
};

float ramp(const float edge[2], float v) {
    return std::clamp((v - edge[0]) / (edge[1] - edge[0]), 0.0f, 1.0f);
}

float scale_of(uint32_t kind_scale) { return static_cast<float>(kind_scale >> 16) / 4096; }
uint32_t pack_kind(uint32_t kind, float scale) {
    return kind | (static_cast<uint32_t>(std::clamp(scale, 0.01f, 15.0f) * 4096) << 16);
}
bool alive(const Block &b, uint32_t i) { return b.alive >> i & 1; }

Cell *find_cell(const Objects *o, int32_t x, int32_t z) {
    for (uint32_t c = o->buckets[cell_hash(x, z) & o->bucket_mask]; c != none; c = o->cells[c].next)
        if (o->cells[c].x == x && o->cells[c].z == z)
            return &o->cells[c];
    return nullptr;
}

void unload(Objects *o, uint32_t index) {
    Cell &c = o->cells[index];
    uint32_t *link = &o->buckets[cell_hash(c.x, c.z) & o->bucket_mask];
    while (*link != index)
        link = &o->cells[*link].next;
    *link = c.next;
    for (uint32_t b = c.first; b != no_block; b = o->blocks[b].next) {
        o->free_blocks[o->free_count++] = b;
        o->version[b]++;
    }
    c.used = false;
    o->loaded--;
}

// Unloads the first cell the clock hand finds that has not been used since it last passed.
bool unload_one(Objects *o) {
    for (uint32_t i = 0; i < o->cell_count * 2; i++) {
        const uint32_t c = o->hand;
        o->hand = (o->hand + 1) % o->cell_count;
        if (o->cells[c].used && !o->cells[c].recent) {
            unload(o, c);
            return true;
        }
        o->cells[c].recent = false;
    }
    return false;
}

uint32_t take_block(Objects *o) {
    while (o->free_count == 0)
        if (!unload_one(o))
            return no_block;
    return o->free_blocks[--o->free_count];
}

uint32_t take_cell(Objects *o) {
    while (o->loaded == o->cell_count)
        if (!unload_one(o))
            return none;
    for (uint32_t i = 0;; i++) {
        const uint32_t c = (o->hand + i) % o->cell_count;
        if (!o->cells[c].used)
            return c;
    }
}

struct Place {
    float x, y, z, radius;
    uint32_t rotation, kind_scale;
};

// Whether the land allows a candidate. Everything comes from the world and the seed.
bool settle(const Objects *o, const Kind &k, uint32_t kind, int32_t cx, int32_t cz, Random *r,
            Place *out) {
    const float x = r->next() * cell_size, z = r->next() * cell_size;
    const float luck = r->next(), turn = r->next() * 6.2831853f;
    const float scale = k.scale[0] + (k.scale[1] - k.scale[0]) * r->next();
    const Position at{{cx, 0, cz}, {x, 0, z}};
    const Land land = world_land(o->world, at);
    const float y = land.ground;
    if (land.water > y - .05f ||
        ramp(k.wet, land.moisture) * ramp(k.height, y) * ramp(k.slope, 1 - land.up) <= luck)
        return false;
    const float q[4] = {0, std::sin(turn / 2), 0, std::cos(turn / 2)};
    const uint32_t packed = pack_kind(kind, scale);
    const float s = scale_of(packed);
    *out = {x, y + k.size[1] * s * (.5f - k.sink), z, k.radius * s, rotation_pack(q), packed};
    return true;
}

bool in_world(const World *w, int32_t x, int32_t z) {
    const float half = w->size / 2;
    const float fx = static_cast<float>(x - w->centre.cell[0]) * cell_size;
    const float fz = static_cast<float>(z - w->centre.cell[2]) * cell_size;
    return fx >= -half && fz >= -half && fx < half && fz < half;
}

// Everything that grows in a cell. Runs on any thread. Returns how many blocks it filled.
uint32_t generate(const Objects *o, int32_t x, int32_t z, Block *out) {
    uint32_t count = 0;
    for (uint32_t k = 0; k < o->kinds->count && in_world(o->world, x, z); k++) {
        const Kind &kind = o->kinds->kinds[k];
        // Cells are generated the same wherever the world sits.
        Random r{mix(cell_hash(x - o->world->centre.cell[0], z - o->world->centre.cell[2]) ^
                     mix(o->seed * 31 + k))};
        const float expected = kind.per_hectare * cell_size * cell_size / 10000;
        const auto tries = static_cast<uint32_t>(expected + r.next());
        for (uint32_t t = 0; t < tries && count < max_slots - 1; t++) {
            Place p;
            if (!settle(o, kind, k, x, z, &r, &p))
                continue;
            const uint32_t i = count % block_objects;
            Block &b = out[count / block_objects];
            if (i == 0) {
                std::memset(&b, 0, sizeof b);
                b.cell[0] = x;
                b.cell[1] = z;
                b.next = no_block;
                b.first_slot = count;
                b.low = 1e9f;
                b.high = -1e9f;
            }
            b.x[i] = p.x;
            b.y[i] = p.y;
            b.z[i] = p.z;
            b.radius[i] = p.radius;
            b.rotation[i] = p.rotation;
            b.kind_scale[i] = p.kind_scale;
            b.alive |= 1u << i;
            b.low = std::min(b.low, p.y - p.radius);
            b.high = std::max(b.high, p.y + p.radius);
            count++;
        }
    }
    return (count + block_objects - 1) / block_objects;
}

// Puts a generated cell into the cache, and applies what has changed there.
uint32_t commit(Objects *o, int32_t x, int32_t z, const Block *made, uint32_t count) {
    const uint32_t index = take_cell(o);
    if (index == none)
        return no_block;
    Cell &c = o->cells[index];
    // Not in use until it is complete: making room must not unload it.
    c = {x, z, no_block, none, false, true};
    uint32_t last = no_block;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t b = take_block(o);
        o->blocks[b] = made[i];
        (last == no_block ? c.first : o->blocks[last].next) = b;
        last = b;
    }
    uint32_t *bucket = &o->buckets[cell_hash(x, z) & o->bucket_mask];
    c.used = true;
    c.next = *bucket;
    *bucket = index;
    o->loaded++;
    // Whatever was taken from here before is no longer in its place.
    for (uint32_t i = o->home_head[cell_hash(x, z) & o->loose_mask]; i != none;
         i = o->home_next[i]) {
        const uint64_t id = o->loose[i].id;
        if ((id & made_bit) || id_x(id) != x || id_z(id) != z)
            continue;
        const auto slot = static_cast<uint32_t>(id & (max_slots - 1)) - 1;
        uint32_t b = c.first;
        for (uint32_t skip = slot / block_objects; skip && b != no_block; skip--)
            b = o->blocks[b].next;
        if (b != no_block)
            o->blocks[b].alive &= ~(1u << (slot % block_objects));
    }
    for (uint32_t b = c.first; b != no_block; b = o->blocks[b].next)
        o->version[b]++;
    return c.first;
}

uint32_t load(Objects *o, int32_t x, int32_t z) {
    return commit(o, x, z, o->scratch, generate(o, x, z, o->scratch));
}

void generate_job(void *data, uint32_t) {
    auto *p = static_cast<Pending *>(data);
    p->count = generate(p->objects, p->x, p->z, p->blocks);
}

uint32_t home_hash(uint64_t id) {
    return (id & made_bit) ? mix(static_cast<uint32_t>(id >> 4)) : cell_hash(id_x(id), id_z(id));
}

uint32_t find_loose(const Objects *o, uint64_t id) {
    for (uint32_t i = o->home_head[home_hash(id) & o->loose_mask]; i != none; i = o->home_next[i])
        if (o->loose[i].id == id)
            return i;
    return none;
}

void link_here(Objects *o, uint32_t i) {
    uint32_t *head =
        &o->here_head[cell_hash(o->loose[i].position.cell[0], o->loose[i].position.cell[2]) &
                      o->loose_mask];
    o->here_next[i] = *head;
    *head = i;
}

void unlink_here(Objects *o, uint32_t i) {
    uint32_t *link =
        &o->here_head[cell_hash(o->loose[i].position.cell[0], o->loose[i].position.cell[2]) &
                      o->loose_mask];
    while (*link != i)
        link = &o->here_next[*link];
    *link = o->here_next[i];
}

void link_home(Objects *o, uint32_t i) {
    uint32_t *head = &o->home_head[home_hash(o->loose[i].id) & o->loose_mask];
    o->home_next[i] = *head;
    *head = i;
}

Block *slot_of(Objects *o, uint64_t id, uint32_t *slot, uint32_t *index) {
    if (!id || (id & made_bit) || !(id & (max_slots - 1)))
        return nullptr;
    uint32_t b = objects_cell(o, id_x(id), id_z(id));
    *slot = static_cast<uint32_t>(id & (max_slots - 1)) - 1;
    for (uint32_t skip = *slot / block_objects; skip && b != no_block; skip--)
        b = o->blocks[b].next;
    *slot %= block_objects;
    *index = b;
    return b != no_block && alive(o->blocks[b], *slot) ? &o->blocks[b] : nullptr;
}

// The record of a touched object, made now if this is the first touch. `none` if there is no
// such object, or no room.
uint32_t loosen(Objects *o, uint64_t id) {
    const uint32_t known = find_loose(o, id);
    if (known != none)
        return (o->loose[known].flags & loose_removed) ? none : known;
    uint32_t slot, index;
    Block *b = slot_of(o, id, &slot, &index);
    if (!b || o->loose_count == o->loose_capacity)
        return none;
    Loose &l = o->loose[o->loose_count];
    std::memset(&l, 0, sizeof l);
    l.id = id;
    l.position = {{b->cell[0], 0, b->cell[1]}, {b->x[slot], 0, b->z[slot]}};
    lw_set_height(&l.position, b->y[slot]);
    l.rotation = b->rotation[slot];
    l.kind_scale = b->kind_scale[slot];
    o->moved_tick[o->loose_count] = 0;
    b->alive &= ~(1u << slot);
    o->version[index]++;
    link_home(o, o->loose_count);
    link_here(o, o->loose_count);
    return o->loose_count++;
}

float loose_radius(const Objects *o, const Loose &l) {
    return o->kinds->kinds[l.kind_scale & 0xffff].radius * scale_of(l.kind_scale);
}

// Calls f(first block) and g(loose index) for each cell that a box around `at` touches.
template <typename F, typename G>
void each_cell(Objects *o, const Position &at, const float low[2], const float high[2], F f, G g) {
    auto cell = [](int32_t base, float v) {
        return base + static_cast<int32_t>(std::floor(v / cell_size));
    };
    const int32_t x0 = cell(at.cell[0], at.local[0] + low[0]),
                  x1 = cell(at.cell[0], at.local[0] + high[0]);
    const int32_t z0 = cell(at.cell[2], at.local[2] + low[1]),
                  z1 = cell(at.cell[2], at.local[2] + high[1]);
    for (int32_t z = z0; z <= z1; z++)
        for (int32_t x = x0; x <= x1; x++) {
            f(objects_cell(o, x, z));
            for (uint32_t i = o->here_head[cell_hash(x, z) & o->loose_mask]; i != none;
                 i = o->here_next[i]) {
                const Loose &l = o->loose[i];
                if (!(l.flags & loose_removed) && l.position.cell[0] == x &&
                    l.position.cell[2] == z)
                    g(l);
            }
        }
}

} // namespace

uint32_t rotation_pack(const float q[4]) {
    uint32_t big = 0;
    for (uint32_t i = 1; i < 4; i++)
        if (std::fabs(q[i]) > std::fabs(q[big]))
            big = i;
    const float flip = q[big] < 0 ? -1.0f : 1.0f;
    uint32_t out = big << 30;
    int shift = 20;
    for (uint32_t i = 0; i < 4; i++)
        if (i != big) {
            const float v = std::clamp(q[i] * flip * .70710678f + .5f, 0.0f, 1.0f);
            out |= static_cast<uint32_t>(v * 1023 + .5f) << shift;
            shift -= 10;
        }
    return out;
}

void rotation_unpack(uint32_t packed, float q[4]) {
    const uint32_t big = packed >> 30;
    float rest = 1;
    int shift = 20;
    for (uint32_t i = 0; i < 4; i++)
        if (i != big) {
            q[i] = (static_cast<float>(packed >> shift & 1023) / 1023 - .5f) * 1.41421356f;
            rest -= q[i] * q[i];
            shift -= 10;
        }
    q[big] = std::sqrt(std::max(rest, 0.0f));
}

bool objects_create(Objects *o, Arena *a, const World *w, const Kinds *k, uint32_t seed,
                    uint32_t max_blocks, uint32_t max_loose, Jobs *jobs) {
    *o = {};
    if (max_blocks <
        2 * max_slots / block_objects) // room for two full cells, so loading cannot fail
        return false;
    o->world = w;
    o->kinds = k;
    o->seed = seed;
    for (uint32_t i = 0; i < k->count; i++)
        o->widest = std::max(o->widest, k->kinds[i].radius * k->kinds[i].scale[1]);
    uint32_t buckets = 1, loose_buckets = 1;
    while (buckets < max_blocks * 2)
        buckets *= 2;
    while (loose_buckets < max_loose)
        loose_buckets *= 2;
    auto ints = [a](size_t n) { return static_cast<uint32_t *>(arena_push(a, n * 4, 16)); };
    o->blocks = static_cast<Block *>(arena_push(a, sizeof(Block) * max_blocks, 64));
    o->free_blocks = ints(max_blocks);
    o->version = ints(max_blocks);
    o->cells = static_cast<Cell *>(arena_push(a, sizeof(Cell) * max_blocks, 16));
    o->buckets = ints(buckets);
    o->loose = static_cast<Loose *>(arena_push(a, sizeof(Loose) * max_loose, 16));
    o->home_head = ints(loose_buckets);
    o->here_head = ints(loose_buckets);
    o->home_next = ints(max_loose);
    o->here_next = ints(max_loose);
    o->moved_tick = ints(max_loose);
    o->before = static_cast<Before *>(arena_push(a, sizeof(Before) * max_loose, 16));
    if (!o->moved_tick || !o->before)
        return false;
    std::memset(o->moved_tick, 0, size_t{max_loose} * 4);
    if (!o->blocks || !o->free_blocks || !o->version || !o->cells || !o->buckets || !o->loose ||
        !o->home_head || !o->here_head || !o->home_next || !o->here_next)
        return false;
    o->scratch = static_cast<Block *>(arena_push(a, sizeof(Block) * max_cell_blocks, 64));
    if (!o->scratch)
        return false;
    if (jobs) {
        o->pending = static_cast<Pending *>(arena_push(a, sizeof(Pending) * max_pending, 64));
        auto *room =
            static_cast<Block *>(arena_push(a, sizeof(Block) * max_cell_blocks * max_pending, 64));
        if (!o->pending || !room)
            return false;
        for (uint32_t i = 0; i < max_pending; i++) {
            Pending *n = new (&o->pending[i]) Pending{};
            n->objects = o;
            n->blocks = room + i * max_cell_blocks;
        }
        o->jobs = jobs;
    }
    o->block_count = max_blocks;
    o->cell_count = max_blocks;
    o->bucket_mask = buckets - 1;
    o->loose_mask = loose_buckets - 1;
    o->loose_capacity = max_loose;
    std::memset(o->version, 0, size_t{max_blocks} * 4);
    std::memset(o->buckets, 0xff, size_t{buckets} * 4);
    std::memset(o->home_head, 0xff, size_t{loose_buckets} * 4);
    std::memset(o->here_head, 0xff, size_t{loose_buckets} * 4);
    for (uint32_t i = 0; i < max_blocks; i++) {
        o->free_blocks[i] = max_blocks - 1 - i;
        o->cells[i] = {};
    }
    o->free_count = max_blocks;
    return true;
}

uint32_t objects_cell(Objects *o, int32_t x, int32_t z) {
    if (Cell *c = find_cell(o, x, z)) {
        c->recent = true;
        return c->first;
    }
    return load(o, x, z);
}

void objects_destroy(Objects *o) {
    for (uint32_t i = 0; o->pending && i < max_pending; i++) {
        jobs_wait(o->jobs, &o->pending[i].group);
        o->pending[i].used = false;
    }
}

bool objects_request(Objects *o, int32_t x, int32_t z) {
    Pending *room = nullptr;
    for (uint32_t i = 0; o->pending && i < max_pending; i++) {
        Pending &p = o->pending[i];
        if (p.used && p.x == x && p.z == z)
            return true;
        if (!p.used && !room)
            room = &p;
    }
    if (!room)
        return false;
    room->x = x;
    room->z = z;
    room->used = true;
    jobs_add(o->jobs, JobKind::background, generate_job, room, 0, &room->group);
    return true;
}

uint32_t objects_collect(Objects *o, uint32_t most) {
    uint32_t n = 0;
    for (uint32_t i = 0; o->pending && i < max_pending && n < most; i++) {
        Pending &p = o->pending[i];
        if (!p.used || !jobs_done(p.group))
            continue;
        p.used = false;
        // The simulation may have needed it before it arrived, and loaded it at once.
        if (!find_cell(o, p.x, p.z)) {
            commit(o, p.x, p.z, p.blocks, p.count);
            n++;
        }
    }
    return n;
}

void objects_load_all(Objects *o, const int32_t (*cells)[2], uint32_t count) {
    if (!o->pending) {
        for (uint32_t i = 0; i < count; i++)
            objects_cell(o, cells[i][0], cells[i][1]);
        return;
    }
    objects_destroy(o); // the room is needed
    for (uint32_t first = 0; first < count; first += max_pending) {
        const uint32_t n = std::min(count - first, max_pending);
        jobs_for(o->jobs, n, 1, [&](uint32_t a, uint32_t b) {
            for (uint32_t i = a; i < b; i++)
                o->pending[i].count =
                    generate(o, cells[first + i][0], cells[first + i][1], o->pending[i].blocks);
        });
        // In order, whichever finished first.
        for (uint32_t i = 0; i < n; i++)
            if (!find_cell(o, cells[first + i][0], cells[first + i][1]))
                commit(o, cells[first + i][0], cells[first + i][1], o->pending[i].blocks,
                       o->pending[i].count);
    }
}

bool objects_cell_loaded(const Objects *o, int32_t x, int32_t z) {
    return find_cell(o, x, z) != nullptr;
}

Found objects_ray(Objects *o, const Position &from, const float d[3], float reach, float radius) {
    Found best;
    best.distance = reach;
    const float margin = o->widest + radius;
    const float low[2] = {std::min(d[0] * reach, 0.0f) - margin,
                          std::min(d[2] * reach, 0.0f) - margin};
    const float high[2] = {std::max(d[0] * reach, 0.0f) + margin,
                           std::max(d[2] * reach, 0.0f) + margin};
    const float height = lw_height(&from);
    // Equal distances go to the lower id, so that the order of searching cannot matter.
    auto better = [&best](float t, uint64_t id) {
        return t < best.distance || (t == best.distance && best.id && id < best.id);
    };
    each_cell(
        o, from, low, high,
        [&](uint32_t b) {
            for (; b != no_block; b = o->blocks[b].next) {
                const Block &k = o->blocks[b];
                const float ox =
                    static_cast<float>(k.cell[0] - from.cell[0]) * cell_size - from.local[0];
                const float oz =
                    static_cast<float>(k.cell[1] - from.cell[2]) * cell_size - from.local[2];
                float t[block_objects];
                for (uint32_t i = 0; i < block_objects; i++) {
                    const float x = k.x[i] + ox, y = k.y[i] - height, z = k.z[i] + oz;
                    const float along = std::clamp(x * d[0] + y * d[1] + z * d[2], 0.0f, reach);
                    const float ex = x - d[0] * along, ey = y - d[1] * along, ez = z - d[2] * along;
                    const float r = k.radius[i] + radius;
                    t[i] = ex * ex + ey * ey + ez * ez <= r * r ? along : 1e9f;
                }
                for (uint32_t i = 0; i < block_objects; i++)
                    if (t[i] <= best.distance && alive(k, i)) {
                        const uint64_t id = make_id(k.cell[0], k.cell[1], k.first_slot + i);
                        if (better(t[i], id))
                            best = {id, t[i]};
                    }
            }
        },
        [&](const Loose &l) {
            float v[3];
            position_between(from, l.position, v);
            const float along = std::clamp(v[0] * d[0] + v[1] * d[1] + v[2] * d[2], 0.0f, reach);
            float away = 0;
            for (int i = 0; i < 3; i++)
                away += (v[i] - d[i] * along) * (v[i] - d[i] * along);
            const float r = loose_radius(o, l) + radius;
            if (away <= r * r && better(along, l.id))
                best = {l.id, along};
        });
    return best;
}

uint32_t objects_near(Objects *o, const Position &at, float radius, uint64_t *ids, uint32_t max) {
    uint32_t n = 0;
    const float margin = o->widest + radius;
    const float low[2] = {-margin, -margin}, high[2] = {margin, margin};
    const float height = lw_height(&at);
    auto add = [&](uint64_t id) {
        if (n < max)
            ids[n] = id;
        n++;
    };
    each_cell(
        o, at, low, high,
        [&](uint32_t b) {
            for (; b != no_block; b = o->blocks[b].next) {
                const Block &k = o->blocks[b];
                const float ox =
                    static_cast<float>(k.cell[0] - at.cell[0]) * cell_size - at.local[0];
                const float oz =
                    static_cast<float>(k.cell[1] - at.cell[2]) * cell_size - at.local[2];
                for (uint32_t i = 0; i < block_objects; i++) {
                    const float x = k.x[i] + ox, y = k.y[i] - height, z = k.z[i] + oz,
                                r = k.radius[i] + radius;
                    if (x * x + y * y + z * z <= r * r && alive(k, i))
                        add(make_id(k.cell[0], k.cell[1], k.first_slot + i));
                }
            }
        },
        [&](const Loose &l) {
            float v[3];
            position_between(at, l.position, v);
            const float r = loose_radius(o, l) + radius;
            if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] <= r * r)
                add(l.id);
        });
    std::sort(ids, ids + std::min(n, max)); // loaded order must not show
    return n;
}

bool objects_get(Objects *o, uint64_t id, LwObject *out) {
    uint32_t rotation, packed, slot, index;
    const uint32_t l = find_loose(o, id);
    if (l != none) {
        if ((o->loose[l].flags & loose_removed))
            return false;
        out->position = o->loose[l].position;
        rotation = o->loose[l].rotation;
        packed = o->loose[l].kind_scale;
    } else if (const Block *b = slot_of(o, id, &slot, &index)) {
        out->position = {{b->cell[0], 0, b->cell[1]}, {b->x[slot], 0, b->z[slot]}};
        lw_set_height(&out->position, b->y[slot]);
        rotation = b->rotation[slot];
        packed = b->kind_scale[slot];
    } else
        return false;
    const Kind &k = o->kinds->kinds[packed & 0xffff];
    out->id = id;
    out->kind = packed & 0xffff;
    out->scale = scale_of(packed);
    out->radius = k.radius * out->scale;
    out->height = k.size[1] * out->scale;
    out->mass = k.mass * out->scale * out->scale * out->scale;
    out->name = k.name;
    rotation_unpack(rotation, out->rotation);
    return true;
}

bool objects_move(Objects *o, uint64_t id, const Position &to, const float rotation[4]) {
    const uint32_t i = loosen(o, id);
    if (i == none)
        return false;
    unlink_here(o, i);
    o->loose[i].position = to;
    if (rotation)
        o->loose[i].rotation = rotation_pack(rotation);
    link_here(o, i);
    return true;
}

bool objects_carry(Objects *o, uint64_t id, const Position &to, uint32_t rotation) {
    const uint32_t i = find_loose(o, id);
    if (i == none || (o->loose[i].flags & loose_removed))
        return false;
    Loose &l = o->loose[i];
    o->before[i] = {l.position, l.rotation};
    o->moved_tick[i] = o->tick;
    if (l.position.cell[0] != to.cell[0] || l.position.cell[2] != to.cell[2]) {
        unlink_here(o, i);
        l.position = to;
        link_here(o, i);
    }
    l.position = to;
    l.rotation = rotation;
    return true;
}

bool objects_keep(Objects *o, uint64_t id) {
    const uint32_t i = loosen(o, id);
    if (i == none)
        return false;
    o->loose[i].flags |= loose_kept;
    return true;
}

bool objects_forget(Objects *o, uint64_t id) {
    const uint32_t i = find_loose(o, id);
    if (i == none || o->loose[i].flags)
        return false;
    auto unlink_home = [o](uint32_t k) {
        uint32_t *link = &o->home_head[home_hash(o->loose[k].id) & o->loose_mask];
        while (*link != k)
            link = &o->home_next[*link];
        *link = o->home_next[k];
    };
    unlink_here(o, i);
    unlink_home(i);
    const uint32_t last = --o->loose_count;
    if (i != last) { // the last record takes its place
        unlink_here(o, last);
        unlink_home(last);
        o->loose[i] = o->loose[last];
        o->before[i] = o->before[last];
        o->moved_tick[i] = o->moved_tick[last];
        link_here(o, i);
        link_home(o, i);
    }
    if (const Cell *c = find_cell(o, id_x(id), id_z(id))) { // it grows back at once where it was
        const auto slot = static_cast<uint32_t>(id & (max_slots - 1)) - 1;
        uint32_t b = c->first;
        for (uint32_t skip = slot / block_objects; skip && b != no_block; skip--)
            b = o->blocks[b].next;
        if (b != no_block) {
            o->blocks[b].alive |= 1u << (slot % block_objects);
            o->version[b]++;
        }
    }
    return true;
}

Loose *objects_loose(Objects *o, uint64_t id, bool touch) {
    const uint32_t i = touch ? loosen(o, id) : find_loose(o, id);
    return i == none || (o->loose[i].flags & loose_removed) ? nullptr : &o->loose[i];
}

uint32_t objects_loose_in(const Objects *o, int32_t x, int32_t z) {
    return o->here_head[cell_hash(x, z) & o->loose_mask];
}

void objects_home(uint64_t id, int32_t *x, int32_t *z) {
    *x = id_x(id);
    *z = id_z(id);
}

bool objects_was_made(uint64_t id) { return id & made_bit; }

uint64_t objects_id(const Block &b, uint32_t slot) {
    return make_id(b.cell[0], b.cell[1], b.first_slot + slot);
}

bool objects_remove(Objects *o, uint64_t id) {
    const uint32_t i = loosen(o, id);
    if (i == none)
        return false;
    o->loose[i].flags |= loose_removed;
    return true;
}

uint64_t objects_make(Objects *o, uint32_t kind, const Position &at, const float rotation[4],
                      float scale) {
    if (kind >= o->kinds->count || o->loose_count == o->loose_capacity)
        return 0;
    Loose &l = o->loose[o->loose_count];
    std::memset(&l, 0, sizeof l);
    o->moved_tick[o->loose_count] = 0;
    l.id = made_bit | ++o->made;
    l.flags = loose_kept;
    l.position = at;
    l.rotation = rotation_pack(rotation);
    // Searches look no further than the widest object, so none may be wider.
    l.kind_scale = pack_kind(kind, std::min(scale, o->widest / o->kinds->kinds[kind].radius));
    link_home(o, o->loose_count);
    link_here(o, o->loose_count);
    o->loose_count++;
    return l.id;
}

bool objects_restore(Objects *o, const Loose *loose, uint32_t count, uint64_t made) {
    if (count > o->loose_capacity)
        return false;
    for (uint32_t i = 0; i < count; i++) // what comes from a file or a network is not trusted
        if (!loose[i].id || (loose[i].kind_scale & 0xffff) >= o->kinds->count)
            return false;
    for (uint32_t i = 0; i < o->cell_count; i++)
        if (o->cells[i].used)
            unload(o, i);
    std::memset(o->home_head, 0xff, (size_t{o->loose_mask} + 1) * 4);
    std::memset(o->here_head, 0xff, (size_t{o->loose_mask} + 1) * 4);
    if (count)
        std::memmove(o->loose, loose, sizeof(Loose) * count);
    o->loose_count = count;
    o->made = made;
    for (uint32_t i = 0; i < count; i++) {
        link_home(o, i);
        link_here(o, i);
    }
    return true;
}

bool objects_slot(const Objects *o, uint64_t id, uint32_t *block, uint32_t *slot) {
    if (!id || (id & made_bit) || find_loose(o, id) != none)
        return false;
    const Cell *c = find_cell(o, id_x(id), id_z(id));
    if (!c)
        return false;
    *slot = static_cast<uint32_t>(id & (max_slots - 1)) - 1;
    *block = c->first;
    for (uint32_t skip = *slot / block_objects; skip && *block != no_block; skip--)
        *block = o->blocks[*block].next;
    *slot %= block_objects;
    return *block != no_block;
}

} // namespace lw
