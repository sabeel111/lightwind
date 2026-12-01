// Jolt appears only in this file.
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/FixedSizeFreeList.h>
#include <Jolt/Core/JobSystemWithBarrier.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/StateRecorder.h>
#include <Jolt/RegisterTypes.h>

#include "objects/shapes.h"
#include "physics/physics.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace lw {
namespace {

// What collides with what.
enum : JPH::ObjectLayer {
    layer_ground,
    layer_fixed,
    layer_fixed_soft,
    layer_moving,
    layer_soft,
    layer_count
};
constexpr JPH::BroadPhaseLayer broad_still{0}, broad_moving{1};

bool collide(JPH::ObjectLayer a, JPH::ObjectLayer b) {
    if (a > b)
        std::swap(a, b);
    switch (b) {
    case layer_moving:
        return a == layer_ground || a == layer_fixed || a == layer_moving;
    case layer_soft: // only the ground stops a bush
        return a == layer_ground;
    default:
        return false;
    }
}

struct Broad final : JPH::BroadPhaseLayerInterface {
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override {
        return l >= layer_moving ? broad_moving : broad_still;
    }
};

struct LayerToBroad final : JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
        return a >= layer_moving && (b == broad_still || a == layer_moving);
    }
};

struct Pairs final : JPH::ObjectLayerPairFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return collide(a, b);
    }
};

// A person is stopped by everything solid.
struct Solid final : JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer l) const override {
        return l == layer_ground || l == layer_fixed || l == layer_moving;
    }
};

// Everything Jolt allocates is counted.
std::atomic<uint64_t> memory_held{0};
constexpr size_t header = 64;

void *allocate_aligned(size_t bytes, size_t align) {
    align = std::max(align, header);
    auto *p = static_cast<unsigned char *>(::operator new(bytes + align, std::align_val_t{align}));
    uint64_t note[2] = {bytes, align};
    std::memcpy(p + align - sizeof note, note, sizeof note);
    memory_held.fetch_add(bytes, std::memory_order_relaxed);
    return p + align;
}

void free_aligned(void *block) {
    if (!block)
        return;
    uint64_t note[2];
    std::memcpy(note, static_cast<unsigned char *>(block) - sizeof note, sizeof note);
    memory_held.fetch_sub(note[0], std::memory_order_relaxed);
    ::operator delete(static_cast<unsigned char *>(block) - note[1], std::align_val_t{note[1]});
}

void *allocate(size_t bytes) { return allocate_aligned(bytes, header); }

void *reallocate(void *block, size_t old, size_t bytes) {
    void *p = allocate(bytes);
    if (block) {
        std::memcpy(p, block, std::min(old, bytes));
        free_aligned(block);
    }
    return p;
}

#ifdef JPH_ENABLE_ASSERTS
bool assert_failed(const char *what, const char *message, const char *file, JPH::uint line) {
    // A limit was reached. physics_step counts it; it is not a mistake.
    if (message && std::strstr(message, "An error occurred during the physics update"))
        return false;
    std::fprintf(stderr, "jolt: %s:%u: %s %s\n", file, line, what, message ? message : "");
    return true; // stop here
}
#endif

void set_up_jolt() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::Allocate = allocate;
        JPH::Reallocate = reallocate;
        JPH::Free = free_aligned;
        JPH::AlignedAllocate = allocate_aligned;
        JPH::AlignedFree = free_aligned;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = assert_failed;
#endif
        JPH::Factory::sInstance = new JPH::Factory;
        JPH::RegisterTypes();
    });
}

// Jolt's jobs run on our pool.
class Pool final : public JPH::JobSystemWithBarrier {
  public:
    explicit Pool(Jobs *jobs) : JobSystemWithBarrier(8), pool(jobs) { list.Init(4096, 4096); }
    ~Pool() override {
        if (pool)
            jobs_wait(pool, &group);
    }
    int GetMaxConcurrency() const override {
        return pool ? static_cast<int>(pool->worker_count) + 1 : 1;
    }
    JobHandle CreateJob(const char *name, JPH::ColorArg color, const JobFunction &f,
                        JPH::uint32 dependencies) override {
        JPH::uint32 i;
        while ((i = list.ConstructObject(name, color, this, f, dependencies)) ==
               JPH::FixedSizeFreeList<Job>::cInvalidObjectIndex)
            std::this_thread::yield();
        Job *job = &list.Get(i);
        JobHandle handle(job);
        if (dependencies == 0)
            QueueJob(job);
        return handle;
    }
    void CreateJobs(const char *name, JPH::ColorArg color, const JobFunction &f, JobHandle *out,
                    JPH::uint32 count, JPH::uint32 dependencies) override {
        for (JPH::uint32 i = 0; i < count; i++)
            out[i] = CreateJob(name, color, f, dependencies);
    }
    void finish() {
        if (pool)
            jobs_wait(pool, &group);
    }

  protected:
    void QueueJob(Job *job) override {
        job->AddRef();
        if (pool)
            jobs_add(pool, JobKind::frame, run, job, 0, &group);
        else
            run(job, 0);
    }
    void QueueJobs(Job **jobs, JPH::uint count) override {
        for (JPH::uint i = 0; i < count; i++)
            QueueJob(jobs[i]);
    }
    void FreeJob(Job *job) override { list.DestructObject(job); }

  private:
    static void run(void *data, uint32_t) {
        auto *job = static_cast<Job *>(data);
        job->Execute();
        job->Release();
    }
    Jobs *pool;
    JobGroup group;
    JPH::FixedSizeFreeList<Job> list;
};

// 32 samples: with sizes that are not a power of two, Jolt 5.7.0 reads outside its blocks.
constexpr int32_t tile_samples = 32, tile_texels = tile_samples - 1;
constexpr float texels_a_tile = tile_texels;
constexpr int32_t cells_near = 1, cells_far = 2; // woken within, put to rest beyond
constexpr float tile_near = 110, tile_far = 220; // metres
constexpr float forget_mass = 200;               // heavier things stay where they were knocked
constexpr int32_t forget_cells = 5;              // no one within this many
constexpr float capsule_radius = .3f, capsule_height = 1.8f;

enum class Is : uint32_t { nothing, ground, fixed, moving };

// What one body is. The table is saved, and bodies are made again from it.
struct Slot {
    uint64_t id; // of an object
    Is is;
    int32_t x, z; // the tile, or the cell that was woken
    uint32_t kind_scale;
};

struct Zone {
    int32_t x, z;
};

struct Wake {
    uint64_t id, striker; // what comes loose, and what struck it (0 for a person)
    float velocity[3];
    float gives; // the mass of the blow: what the striker loses
};

} // namespace

struct Physics final : JPH::ContactListener, JPH::CharacterContactListener {
    Objects *o = nullptr;
    PhysicsLimits limits;
    Broad broad;
    LayerToBroad to_broad;
    Pairs pairs;
    Pool *pool = nullptr;
    JPH::TempAllocatorImplWithMallocFallback *scratch = nullptr;
    JPH::PhysicsSystem *system = nullptr;
    JPH::BodyInterface *bodies = nullptr;
    JPH::ShapeRefC shapes[max_kinds];
    JPH::Ref<JPH::CharacterVirtual> people[LW_MAX_PLAYERS];

    Slot *slots = nullptr;
    uint32_t *free_slots = nullptr;
    uint32_t free_count = 0, highest = 0;
    uint32_t *table = nullptr; // object id to slot, open addressing
    uint32_t table_mask = 0;
    Zone *zones = nullptr; // cells that are awake
    uint32_t zone_count = 0, max_zones = 0;
    Zone *tiles = nullptr;
    uint32_t tile_count = 0, max_tiles = 0;
    Position attended[LW_MAX_PLAYERS];
    uint32_t attended_count = 0, sweep = 0;

    std::mutex wake_lock;
    Wake *wakes = nullptr;
    std::atomic<uint32_t> wake_count{0};
    uint32_t max_wakes = 0;
    uint32_t *list = nullptr; // room for every loose object
    struct Read {
        Position at;
        uint32_t rotation;
        float ground;
    };
    JPH::BodyIDVector active;
    JPH::Array<Read> read;
    Jobs *jobs = nullptr;
    PhysicsStats stats{};

    void OnContactAdded(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &m,
                        JPH::ContactSettings &settings) override {
        touch(a, b, m, settings);
    }
    void OnContactPersisted(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &m,
                            JPH::ContactSettings &settings) override {
        touch(a, b, m, settings);
    }
    void OnContactAdded(const JPH::CharacterVirtual *c, const JPH::CharacterContact &contact,
                        JPH::CharacterContactSettings &) override {
        walk_into(c, contact);
    }
    void OnContactPersisted(const JPH::CharacterVirtual *c, const JPH::CharacterContact &contact,
                            JPH::CharacterContactSettings &) override {
        walk_into(c, contact);
    }

    void touch(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &m,
               JPH::ContactSettings &settings);
    void walk_into(const JPH::CharacterVirtual *c, const JPH::CharacterContact &contact);
    // False if there is no room to free anything more, so it stays solid.
    bool wake(uint64_t id, JPH::Vec3 v, uint64_t striker, float striker_gives) {
        std::lock_guard<std::mutex> lock(wake_lock);
        const uint32_t n = wake_count.load(std::memory_order_relaxed);
        if (n == max_wakes || o->loose_count + n >= o->loose_capacity)
            return false;
        wakes[n] = {id, striker, {v.GetX(), v.GetY(), v.GetZ()}, striker_gives};
        wake_count.store(n + 1, std::memory_order_relaxed);
        return true;
    }
};

namespace {

uint32_t hash(uint64_t id) {
    id = (id ^ (id >> 30)) * 0xbf58476d1ce4e5b9u;
    id = (id ^ (id >> 27)) * 0x94d049bb133111ebu;
    return static_cast<uint32_t>(id ^ (id >> 31));
}

constexpr uint32_t none = UINT32_MAX;

uint32_t find(const Physics *p, uint64_t id) {
    for (uint32_t i = hash(id) & p->table_mask; p->table[i] != none; i = (i + 1) & p->table_mask)
        if (p->slots[p->table[i]].id == id)
            return p->table[i];
    return none;
}

void table_add(Physics *p, uint32_t slot) {
    uint32_t i = hash(p->slots[slot].id) & p->table_mask;
    while (p->table[i] != none)
        i = (i + 1) & p->table_mask;
    p->table[i] = slot;
}

void table_remove(Physics *p, uint64_t id) {
    uint32_t i = hash(id) & p->table_mask;
    while (p->slots[p->table[i]].id != id)
        i = (i + 1) & p->table_mask;
    p->table[i] = none;
    for (uint32_t k = (i + 1) & p->table_mask; p->table[k] != none; k = (k + 1) & p->table_mask) {
        const uint32_t want = hash(p->slots[p->table[k]].id) & p->table_mask;
        if (((k - want) & p->table_mask) >= ((k - i) & p->table_mask)) { // it may move into the gap
            p->table[i] = p->table[k];
            p->table[k] = none;
            i = k;
        }
    }
}

JPH::BodyID body_of(uint32_t slot) { return JPH::BodyID(slot, 1); }

// Physics measures from the centre of the world, in doubles, so it does not matter where that is.
JPH::RVec3 to_jolt(const Physics *p, const Position &at) {
    const Position &c = p->o->world->centre;
    auto axis = [&](int i) {
        return static_cast<double>(at.cell[i] - c.cell[i]) * static_cast<double>(cell_size) +
               static_cast<double>(at.local[i]) - static_cast<double>(c.local[i]);
    };
    return {axis(0), axis(1), axis(2)};
}

Position from_jolt(const Physics *p, JPH::RVec3Arg v) {
    Position at = position_at(v.GetX(), v.GetY(), v.GetZ());
    for (int i = 0; i < 3; i++)
        at.cell[i] += p->o->world->centre.cell[i];
    return position_moved(at, p->o->world->centre.local[0], p->o->world->centre.local[1],
                          p->o->world->centre.local[2]);
}

float scale_of(uint32_t kind_scale) { return static_cast<float>(kind_scale >> 16) / 4096; }

JPH::Quat to_quat(uint32_t packed) {
    float q[4];
    rotation_unpack(packed, q);
    return JPH::Quat(q[0], q[1], q[2], q[3]).Normalized();
}

uint32_t pack_quat(JPH::QuatArg q) {
    const float v[4] = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
    return rotation_pack(v);
}

float mass_of(const Physics *p, uint32_t kind_scale) {
    const float s = scale_of(kind_scale);
    return p->o->kinds->kinds[kind_scale & 0xffff].mass * s * s * s;
}

bool make_shapes(Physics *p) {
    for (uint32_t k = 0; k < p->o->kinds->count; k++) {
        const Kind &kind = p->o->kinds->kinds[k];
        const JPH::Vec3 size(kind.size[0], kind.size[1], kind.size[2]);
        JPH::Shape::ShapeResult r;
        if (kind.shape == Shape::box)
            r = JPH::BoxShapeSettings(size * .5f, std::min(.02f, size.ReduceMin() * .2f)).Create();
        else {
            ShapeVertex v[shape_vertices];
            uint16_t index[shape_indices];
            uint32_t vertices, indices;
            shape_mesh(kind.shape, false, v, &vertices, index, &indices);
            JPH::Array<JPH::Vec3> points;
            for (uint32_t i = 0; i < vertices; i++)
                points.push_back(JPH::Vec3(v[i].p[0], v[i].p[1], v[i].p[2]) * size);
            r = JPH::ConvexHullShapeSettings(points, std::min(.02f, size.ReduceMin() * .1f))
                    .Create();
        }
        if (r.HasError()) {
            std::fprintf(stderr, "physics: the shape of %s: %s\n", kind.name, r.GetError().c_str());
            return false;
        }
        p->shapes[k] = r.Get();
    }
    return true;
}

uint32_t take_slot(Physics *p) {
    if (!p->free_count)
        return none;
    const uint32_t s = p->free_slots[--p->free_count];
    p->highest = std::max(p->highest, s + 1);
    return s;
}

void drop_slot(Physics *p, uint32_t s) {
    p->bodies->RemoveBody(body_of(s));
    p->bodies->DestroyBody(body_of(s));
    if (p->slots[s].is != Is::ground)
        table_remove(p, p->slots[s].id);
    p->slots[s] = {};
    p->free_slots[p->free_count++] = s;
}

// Makes the body for a slot that has already been filled in.
bool make_body(Physics *p, uint32_t s, const Position &at, uint32_t rotation, uint32_t kind_scale,
               bool awake) {
    const Slot &slot = p->slots[s];
    const Kind &kind = p->o->kinds->kinds[kind_scale & 0xffff];
    const bool moving = slot.is == Is::moving, solid = kind.solid > 0;
    const JPH::ShapeRefC shape = new JPH::ScaledShape(p->shapes[kind_scale & 0xffff],
                                                      JPH::Vec3::sReplicate(scale_of(kind_scale)));
    JPH::BodyCreationSettings b(shape, to_jolt(p, at), to_quat(rotation),
                                moving ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static,
                                moving ? (solid ? layer_moving : layer_soft)
                                       : (solid ? layer_fixed : layer_fixed_soft));
    b.mFriction = kind.friction;
    b.mRestitution = kind.bounce;
    b.mAngularDamping = .25f;
    b.mMaxLinearVelocity = 120;
    b.mUserData = s;
    if (moving) {
        // Not swept (LinearCast): which of two equal hits it takes depends on the order of Jolt's
        // tree, so a restored run could differ. write_back keeps things above the ground.
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        b.mMassPropertiesOverride.mMass = std::max(mass_of(p, kind_scale), .05f);
    }
    if (!p->bodies->CreateBodyWithID(body_of(s), b))
        return false;
    p->bodies->AddBody(body_of(s),
                       awake ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
    return true;
}

uint32_t add_object(Physics *p, Is is, uint64_t id, int32_t x, int32_t z, const Position &at,
                    uint32_t rotation, uint32_t kind_scale, bool awake) {
    const uint32_t s = take_slot(p);
    if (s == none) {
        p->stats.errors++;
        return none;
    }
    p->slots[s] = {id, is, x, z, kind_scale};
    if (!make_body(p, s, at, rotation, kind_scale, awake)) {
        p->slots[s] = {};
        p->free_slots[p->free_count++] = s;
        p->stats.errors++;
        return none;
    }
    table_add(p, s);
    return s;
}

bool make_tile(Physics *p, uint32_t s) {
    const World *w = p->o->world;
    const float texel = w->size / world_texels;
    float h[tile_samples * tile_samples];
    for (int32_t z = 0; z < tile_samples; z++)
        for (int32_t x = 0; x < tile_samples; x++)
            h[z * tile_samples + x] =
                world_corner(w, p->slots[s].x * tile_texels + x, p->slots[s].z * tile_texels + z);
    JPH::HeightFieldShapeSettings f(h, JPH::Vec3::sZero(), JPH::Vec3(texel, 1, texel),
                                    tile_samples);
    f.mBitsPerSample = 16;
    const JPH::Shape::ShapeResult r = f.Create();
    if (r.HasError())
        return false;
    const JPH::RVec3 at(
        static_cast<double>(p->slots[s].x * tile_texels) * static_cast<double>(texel) -
            static_cast<double>(w->size) / 2,
        0,
        static_cast<double>(p->slots[s].z * tile_texels) * static_cast<double>(texel) -
            static_cast<double>(w->size) / 2);
    JPH::BodyCreationSettings b(r.Get(), at, JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                layer_ground);
    b.mFriction = .8f;
    b.mUserData = s;
    if (!p->bodies->CreateBodyWithID(body_of(s), b))
        return false;
    p->bodies->AddBody(body_of(s), JPH::EActivation::DontActivate);
    return true;
}

bool zone_is_awake(const Physics *p, int32_t x, int32_t z) {
    for (uint32_t i = 0; i < p->zone_count; i++)
        if (p->zones[i].x == x && p->zones[i].z == z)
            return true;
    return false;
}

// The distance in cells to whoever is nearest.
int32_t cells_away(const Physics *p, int32_t x, int32_t z) {
    int32_t best = INT32_MAX;
    for (uint32_t i = 0; i < p->attended_count; i++)
        best = std::min(best, std::max(std::abs(p->attended[i].cell[0] - x),
                                       std::abs(p->attended[i].cell[2] - z)));
    return best;
}

void wake_zone(Physics *p, int32_t x, int32_t z) {
    if (p->zone_count == p->max_zones) {
        p->stats.errors++;
        return;
    }
    p->zones[p->zone_count++] = {x, z};
    Objects *o = p->o;
    for (uint32_t b = objects_cell(o, x, z); b != no_block; b = o->blocks[b].next)
        for (uint32_t i = 0; i < block_objects; i++) {
            const Block &k = o->blocks[b];
            const uint64_t id = objects_id(k, i);
            if (!(k.alive >> i & 1) || find(p, id) != none)
                continue;
            Position at = {{x, 0, z}, {k.x[i], 0, k.z[i]}};
            lw_set_height(&at, k.y[i]);
            add_object(p, Is::fixed, id, x, z, at, k.rotation[i], k.kind_scale[i], false);
        }
    // Loose ones in the order of their records, which every run agrees on.
    uint32_t *list = p->list, n = 0;
    for (uint32_t i = objects_loose_in(o, x, z); i != none; i = o->here_next[i])
        if (o->loose[i].position.cell[0] == x && o->loose[i].position.cell[2] == z &&
            !(o->loose[i].flags & loose_removed))
            list[n++] = i;
    std::sort(list, list + n);
    for (uint32_t k = 0; k < n; k++) {
        const Loose &l = o->loose[list[k]];
        if (find(p, l.id) == none)
            add_object(p, Is::moving, l.id, x, z, l.position, l.rotation, l.kind_scale, false);
    }
}

double tile_away(const Physics *p, const Zone &t) {
    const World *w = p->o->world;
    const double size =
        static_cast<double>(w->size) / world_texels * static_cast<double>(texels_a_tile);
    double best = 1e18;
    for (uint32_t i = 0; i < p->attended_count; i++) {
        const JPH::RVec3 at = to_jolt(p, p->attended[i]);
        const double x = t.x * size - static_cast<double>(w->size) / 2,
                     z = t.z * size - static_cast<double>(w->size) / 2;
        const double dx = std::max({x - at.GetX(), at.GetX() - x - size, 0.0});
        const double dz = std::max({z - at.GetZ(), at.GetZ() - z - size, 0.0});
        best = std::min(best, std::max(dx, dz));
    }
    return best;
}

void update_zones(Physics *p) {
    bool dropped = false;
    for (uint32_t i = p->zone_count; i-- > 0;)
        if (cells_away(p, p->zones[i].x, p->zones[i].z) > cells_far) {
            p->zones[i] = p->zones[--p->zone_count];
            dropped = true;
        }
    for (uint32_t i = p->tile_count; i-- > 0;)
        if (tile_away(p, p->tiles[i]) > static_cast<double>(tile_far)) {
            p->tiles[i] = p->tiles[--p->tile_count];
            dropped = true;
        }
    if (dropped) {
        for (uint32_t s = 0; s < p->highest; s++) {
            const Slot &slot = p->slots[s];
            const bool gone = slot.is == Is::ground
                                  ? tile_away(p, {slot.x, slot.z}) > static_cast<double>(tile_far)
                              : slot.is == Is::nothing ? false
                                                       : !zone_is_awake(p, slot.x, slot.z);
            if (gone)
                drop_slot(p, s);
        }
        while (p->highest && p->slots[p->highest - 1].is == Is::nothing)
            p->highest--;
    }
    const World *w = p->o->world;
    const double tile =
        static_cast<double>(w->size) / world_texels * static_cast<double>(texels_a_tile);
    constexpr int32_t last = (world_texels - 1) / tile_texels;
    for (uint32_t i = 0; i < p->attended_count; i++) {
        const JPH::RVec3 at = to_jolt(p, p->attended[i]);
        auto index = [&](double v) {
            return static_cast<int32_t>(std::floor((v + static_cast<double>(w->size) / 2) / tile));
        };
        const auto r = static_cast<double>(tile_near);
        for (int32_t z = std::max(index(at.GetZ() - r), 0);
             z <= std::min(index(at.GetZ() + r), last); z++)
            for (int32_t x = std::max(index(at.GetX() - r), 0);
                 x <= std::min(index(at.GetX() + r), last); x++) {
                bool there = p->tile_count == p->max_tiles;
                for (uint32_t k = 0; k < p->tile_count && !there; k++)
                    there = p->tiles[k].x == x && p->tiles[k].z == z;
                if (there)
                    continue;
                const uint32_t s = take_slot(p);
                if (s == none)
                    continue;
                p->slots[s] = {0, Is::ground, x, z, 0};
                if (make_tile(p, s))
                    p->tiles[p->tile_count++] = {x, z};
                else {
                    p->slots[s] = {};
                    p->free_slots[p->free_count++] = s;
                    p->stats.errors++;
                }
            }
        for (int32_t dz = -cells_near; dz <= cells_near; dz++)
            for (int32_t dx = -cells_near; dx <= cells_near; dx++) {
                const int32_t x = p->attended[i].cell[0] + dx, z = p->attended[i].cell[2] + dz;
                if (!zone_is_awake(p, x, z))
                    wake_zone(p, x, z);
            }
    }
}

// Turns an untouched object into a moving one.
uint32_t loosen(Physics *p, uint64_t id, JPH::Vec3Arg velocity) {
    const uint32_t s = find(p, id);
    if (s == none || p->slots[s].is == Is::moving)
        return s;
    const int32_t x = p->slots[s].x, z = p->slots[s].z;
    const Loose *l = objects_loose(p->o, id, true);
    if (!l) { // no room to remember it, so it stays where it is
        p->stats.errors++;
        return none;
    }
    const Loose copy = *l;
    drop_slot(p, s);
    const uint32_t n =
        add_object(p, Is::moving, id, x, z, copy.position, copy.rotation, copy.kind_scale, true);
    if (n != none)
        p->bodies->SetLinearVelocity(body_of(n), velocity);
    return n;
}

void apply_wakes(Physics *p) {
    const uint32_t n = p->wake_count.load();
    // Contacts are found on many threads, in any order.
    std::sort(p->wakes, p->wakes + n, [](const Wake &a, const Wake &b) {
        return a.id != b.id ? a.id < b.id
               : a.striker != b.striker
                   ? a.striker < b.striker
                   : std::memcmp(a.velocity, b.velocity, sizeof a.velocity) < 0;
    });
    for (uint32_t i = 0; i < n; i++) {
        const Wake &w = p->wakes[i];
        if (i && w.id == p->wakes[i - 1].id)
            continue;
        const JPH::Vec3 v(w.velocity[0], w.velocity[1], w.velocity[2]);
        if (loosen(p, w.id, v) == none)
            continue;
        const uint32_t s = find(p, w.striker);
        if (s != none && p->slots[s].is == Is::moving)
            p->bodies->AddImpulse(body_of(s), v * -w.gives);
    }
    p->wake_count.store(0);
}

void write_back(Physics *p) {
    p->active.clear();
    p->system->GetActiveBodies(JPH::EBodyType::RigidBody, p->active);
    std::sort(p->active.begin(), p->active.end());
    p->stats.awake = static_cast<uint32_t>(p->active.size());
    // Reading and packing is done by everyone; changing things is done in order, by one.
    const auto count = static_cast<uint32_t>(p->active.size());
    p->read.resize(count);
    jobs_for(p->jobs, count, 64, [p](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            JPH::RVec3 v;
            JPH::Quat q;
            p->bodies->GetPositionAndRotation(p->active[i], v, q);
            p->read[i] = {from_jolt(p, v), pack_quat(q), 0};
            p->read[i].ground = world_ground(p->o->world, p->read[i].at);
        }
    });
    for (uint32_t i = 0; i < count; i++) {
        const JPH::BodyID b = p->active[i];
        const uint32_t s = b.GetIndex();
        const Position &at = p->read[i].at;
        objects_carry(p->o, p->slots[s].id, at, p->read[i].rotation);
        // Out of everyone's reach: it rests where it is.
        if (!zone_is_awake(p, at.cell[0], at.cell[2])) {
            drop_slot(p, s);
            continue;
        }
        p->slots[s].x = at.cell[0];
        p->slots[s].z = at.cell[2];
        // Anything may outrun a step and end below the ground. It comes back to the surface.
        const float floor = p->read[i].ground;
        const Kind &kind = p->o->kinds->kinds[p->slots[s].kind_scale & 0xffff];
        const float half = kind.size[1] * scale_of(p->slots[s].kind_scale) * .5f;
        if (lw_height(&at) < floor - half) {
            Position up = at;
            lw_set_height(&up, floor + half);
            const JPH::Vec3 fell = p->bodies->GetLinearVelocity(b);
            p->bodies->SetPositionAndRotation(b, to_jolt(p, up), to_quat(p->read[i].rotation),
                                              JPH::EActivation::Activate);
            p->bodies->SetLinearVelocity(b, JPH::Vec3(fell.GetX() * .6f,
                                                      std::max(fell.GetY() * -kind.bounce, 0.0f),
                                                      fell.GetZ() * .6f));
            objects_carry(p->o, p->slots[s].id, up, p->read[i].rotation);
        }
    }
}

// A few records each step, so that forgetting costs nothing noticeable.
void forget(Physics *p) {
    Objects *o = p->o;
    const bool tight = o->loose_count > o->loose_capacity / 10 * 9;
    uint32_t look = std::min(o->loose_count, tight ? 1024u : 64u);
    while (look-- && o->loose_count) {
        if (p->sweep >= o->loose_count)
            p->sweep = 0;
        const Loose &l = o->loose[p->sweep];
        int32_t x, z;
        objects_home(l.id, &x, &z);
        // Neither where it lies nor where it grows may anyone be near enough to notice.
        const bool unseen = l.flags == 0 && !objects_was_made(l.id) && find(p, l.id) == none &&
                            cells_away(p, l.position.cell[0], l.position.cell[2]) > forget_cells &&
                            cells_away(p, x, z) > forget_cells;
        if (unseen && (tight || mass_of(p, l.kind_scale) < forget_mass)) {
            objects_forget(o, l.id);
            p->stats.forgotten++;
        } else
            p->sweep++;
    }
}

struct Recorder final : JPH::StateRecorder {
    unsigned char *out = nullptr;
    const unsigned char *in = nullptr;
    size_t at = 0, room = 0;
    bool failed = false;
    void WriteBytes(const void *data, size_t n) override {
        if (out && at + n <= room)
            std::memcpy(out + at, data, n);
        at += n;
    }
    void ReadBytes(void *data, size_t n) override {
        if (at + n > room) {
            failed = true;
            std::memset(data, 0, n);
            return;
        }
        std::memcpy(data, in + at, n);
        at += n;
    }
    bool IsFailed() const override { return failed; }
    bool IsEOF() const override { return at >= room; }
};

struct SavedHeader {
    uint32_t magic, highest, free_count, zone_count, tile_count, sweep, wake_count, spare;
};

void clear(Physics *p) {
    for (uint32_t s = 0; s < p->highest; s++)
        if (p->slots[s].is != Is::nothing) {
            p->bodies->RemoveBody(body_of(s));
            p->bodies->DestroyBody(body_of(s));
            p->slots[s] = {};
        }
    std::memset(p->table, 0xff, (size_t{p->table_mask} + 1) * 4);
    p->highest = p->zone_count = p->tile_count = 0;
    p->wake_count.store(0);
}

} // namespace

// A moving body has struck something that has never moved. If it is struck hard enough for its
// weight, it comes loose, with the speed such a blow would give it.
void Physics::touch(const JPH::Body &a, const JPH::Body &b, const JPH::ContactManifold &m,
                    JPH::ContactSettings &settings) {
    const bool a_fixed = a.GetObjectLayer() == layer_fixed,
               b_fixed = b.GetObjectLayer() == layer_fixed;
    if (a_fixed == b_fixed)
        return;
    const JPH::Body &still = a_fixed ? a : b, &moving = a_fixed ? b : a;
    if (!moving.IsDynamic())
        return;
    // From the moving body into the still one.
    const JPH::Vec3 into = a_fixed ? -m.mWorldSpaceNormal : m.mWorldSpaceNormal;
    const JPH::Vec3 at =
        JPH::Vec3(m.GetWorldSpaceContactPointOn1(0) - moving.GetCenterOfMassPosition());
    const float speed =
        (moving.GetLinearVelocity() + moving.GetAngularVelocity().Cross(at)).Dot(into);
    const float mass = 1 / moving.GetMotionProperties()->GetInverseMass();
    const auto slot = static_cast<uint32_t>(still.GetUserData());
    // Read only what does not change during a step.
    const uint64_t id = slots[slot].id;
    const float other = mass_of(this, slots[slot].kind_scale);
    if (speed > .4f && mass * speed > other * .25f) {
        const JPH::Vec3 v = into * (speed * mass / (mass + other));
        // This blow passes through it. Otherwise a pebble that never moved would stop a boulder
        // dead, for a step, and take all that it has.
        if (wake(id, v, slots[moving.GetUserData()].id, other))
            settings.mIsSensor = true;
    }
}

// So does what a person walks into, if they could move it.
void Physics::walk_into(const JPH::CharacterVirtual *c, const JPH::CharacterContact &contact) {
    const uint32_t s = contact.mBodyB.GetIndex();
    if (s >= limits.bodies || slots[s].is != Is::fixed ||
        o->kinds->kinds[slots[s].kind_scale & 0xffff].solid <= 0)
        return;
    const JPH::Vec3 into = -contact.mContactNormal;
    const float speed = c->GetLinearVelocity().Dot(into), mass = mass_of(this, slots[s].kind_scale);
    // Not by standing on it, only by walking against it.
    if (std::fabs(into.GetY()) < .7f && speed > .5f && mass < 120)
        wake(slots[s].id, into * (speed * 80 / (80 + mass)) * .6f, 0, 0);
}

Physics *physics_create(Objects *o, Arena *a, Jobs *jobs, const PhysicsLimits &limits) {
    set_up_jolt();
    auto *p = new Physics;
    p->o = o;
    p->jobs = jobs;
    p->limits = limits;
    auto ints = [a](size_t n) { return static_cast<uint32_t *>(arena_push(a, n * 4, 16)); };
    uint32_t table = 1;
    while (table < limits.bodies * 2)
        table *= 2;
    p->max_zones = LW_MAX_PLAYERS * (cells_far * 2 + 1) * (cells_far * 2 + 1);
    p->max_tiles = 4096;
    p->max_wakes = 8192;
    p->slots = static_cast<Slot *>(arena_push(a, sizeof(Slot) * limits.bodies, 16));
    p->free_slots = ints(limits.bodies);
    p->table = ints(table);
    p->list = ints(o->loose_capacity);
    p->zones = static_cast<Zone *>(arena_push(a, sizeof(Zone) * p->max_zones, 16));
    p->tiles = static_cast<Zone *>(arena_push(a, sizeof(Zone) * p->max_tiles, 16));
    p->wakes = static_cast<Wake *>(arena_push(a, sizeof(Wake) * p->max_wakes, 16));
    if (!p->list || !p->slots || !p->free_slots || !p->table || !p->zones || !p->tiles ||
        !p->wakes || !make_shapes(p)) {
        delete p;
        return nullptr;
    }
    p->table_mask = table - 1;
    std::memset(p->table, 0xff, size_t{table} * 4);
    for (uint32_t i = 0; i < limits.bodies; i++) {
        p->slots[i] = {};
        p->free_slots[i] = limits.bodies - 1 - i;
    }
    p->free_count = limits.bodies;
    p->pool = new Pool(jobs);
    p->scratch =
        new JPH::TempAllocatorImplWithMallocFallback(static_cast<JPH::uint>(limits.scratch));
    p->system = new JPH::PhysicsSystem;
    p->system->Init(limits.bodies, 0, limits.pairs, limits.contacts, p->broad, p->to_broad,
                    p->pairs);
    p->system->SetGravity(JPH::Vec3(0, -9.81f, 0));
    p->system->SetContactListener(p);
    p->bodies = &p->system->GetBodyInterfaceNoLock();
    return p;
}

void physics_destroy(Physics *p) {
    if (!p)
        return;
    if (p->system) {
        clear(p);
        for (auto &c : p->people)
            c = nullptr;
    }
    delete p->system;
    delete p->scratch;
    delete p->pool;
    delete p;
}

void physics_attend(Physics *p, const Position &at) {
    if (p->attended_count < LW_MAX_PLAYERS)
        p->attended[p->attended_count++] = at;
}

void physics_step(Physics *p, float dt) {
    p->o->tick++;
    update_zones(p);
    apply_wakes(p);
    if (p->system->Update(dt, 1, p->scratch, p->pool) != JPH::EPhysicsUpdateError::None)
        p->stats.errors++;
    p->pool->finish();
    write_back(p);
    forget(p);
    p->attended_count = 0;
}

static void make_person(Physics *p, uint32_t player) {
    JPH::CharacterVirtualSettings s;
    s.mID = JPH::CharacterID(player + 1);
    s.mShape = JPH::RotatedTranslatedShapeSettings(
                   JPH::Vec3(0, capsule_height / 2, 0), JPH::Quat::sIdentity(),
                   new JPH::CapsuleShape(capsule_height / 2 - capsule_radius, capsule_radius))
                   .Create()
                   .Get();
    s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -capsule_radius);
    s.mMaxSlopeAngle = JPH::DegreesToRadians(50);
    s.mMass = 80;
    s.mMaxStrength = 350;
    p->people[player] =
        new JPH::CharacterVirtual(&s, JPH::RVec3::sZero(), JPH::Quat::sIdentity(), 0, p->system);
    p->people[player]->SetListener(p);
}

bool physics_walk(Physics *p, uint32_t player, Position *feet, float velocity[3],
                  const float want[2], float jump, float dt) {
    if (player >= LW_MAX_PLAYERS)
        return false;
    JPH::Ref<JPH::CharacterVirtual> &c = p->people[player];
    const JPH::RVec3 at = to_jolt(p, *feet);
    if (!c)
        make_person(p, player);
    const JPH::DefaultBroadPhaseLayerFilter broad(p->to_broad, layer_moving);
    const Solid solid;
    JPH::Vec3 v(velocity[0], velocity[1], velocity[2]);
    // It remembers nothing between steps: all of it is in the game's own state.
    c->SetPosition(at);
    c->SetLinearVelocity(v);
    c->RefreshContacts(broad, solid, {}, {}, *p->scratch);
    c->UpdateGroundVelocity();
    const bool standing = c->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    const JPH::Vec3 under = standing ? c->GetGroundVelocity() : JPH::Vec3::sZero();
    const float ease = 1 - std::exp(-dt * (standing ? 12.0f : 1.5f));
    const JPH::Vec3 aim(want[0] + under.GetX(), 0, want[1] + under.GetZ());
    const JPH::Vec3 flat =
        JPH::Vec3(v.GetX(), 0, v.GetZ()) + (aim - JPH::Vec3(v.GetX(), 0, v.GetZ())) * ease;
    float up = v.GetY();
    if (standing && up - under.GetY() < .1f)
        up = under.GetY() + jump;
    v = flat + JPH::Vec3(0, up - 9.81f * dt, 0);
    c->SetLinearVelocity(v);
    JPH::CharacterVirtual::ExtendedUpdateSettings u;
    if (jump > 0 && standing)
        u.mStickToFloorStepDown = JPH::Vec3::sZero();
    c->ExtendedUpdate(dt, p->system->GetGravity(), u, broad, solid, {}, {}, *p->scratch);
    v = c->GetLinearVelocity();
    *feet = from_jolt(p, c->GetPosition());
    velocity[0] = v.GetX();
    velocity[1] = v.GetY();
    velocity[2] = v.GetZ();
    return c->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

bool physics_hold(Physics *p, uint64_t id, const Position &to, float strength) {
    uint32_t s = find(p, id);
    if (s == none)
        return false;
    const float mass = std::max(mass_of(p, p->slots[s].kind_scale), .05f);
    if (p->slots[s].is == Is::fixed) {
        if (strength < mass * 9.81f * .35f)
            return true; // it does not even stir
        s = loosen(p, id, JPH::Vec3::sZero());
        if (s == none)
            return false;
    }
    objects_keep(p->o, id);
    const JPH::BodyID b = body_of(s);
    JPH::RVec3 at;
    JPH::Quat q;
    p->bodies->GetPositionAndRotation(b, at, q);
    // A critically damped spring, and its weight, as far as strength reaches.
    constexpr float stiff = 14;
    const JPH::Vec3 away(to_jolt(p, to) - at), v = p->bodies->GetLinearVelocity(b);
    JPH::Vec3 force = (away * stiff * stiff - v * 2 * stiff + JPH::Vec3(0, 9.81f, 0)) * mass;
    const float length = force.Length();
    if (length > strength)
        force *= strength / length;
    p->bodies->ActivateBody(b);
    p->bodies->AddForce(b, force);
    p->bodies->SetAngularVelocity(b, p->bodies->GetAngularVelocity(b) * .85f);
    return true;
}

bool physics_push(Physics *p, uint64_t id, const float impulse[3]) {
    const uint32_t s = loosen(p, id, JPH::Vec3::sZero());
    if (s == none)
        return false;
    objects_keep(p->o, id);
    p->bodies->ActivateBody(body_of(s));
    p->bodies->AddImpulse(body_of(s), JPH::Vec3(impulse[0], impulse[1], impulse[2]));
    return true;
}

bool physics_speed(const Physics *p, uint64_t id, float velocity[3]) {
    const uint32_t s = find(p, id);
    if (s == none || !p->bodies->IsActive(body_of(s)))
        return false;
    const JPH::Vec3 v = p->bodies->GetLinearVelocity(body_of(s));
    for (int i = 0; i < 3; i++)
        velocity[i] = v[static_cast<JPH::uint>(i)];
    return true;
}

void physics_moved(Physics *p, uint64_t id) {
    const uint32_t s = find(p, id);
    if (s != none)
        drop_slot(p, s);
    const Loose *l = objects_loose(p->o, id, false);
    if (l && zone_is_awake(p, l->position.cell[0], l->position.cell[2]))
        add_object(p, Is::moving, id, l->position.cell[0], l->position.cell[2], l->position,
                   l->rotation, l->kind_scale, true);
}

namespace {

// The nearest hit. Equal ones go to the lower id: the order they are found in must not matter.
struct Nearest final : JPH::CastShapeCollector {
    const Physics *p;
    float best = 2;
    uint64_t id = 0;
    explicit Nearest(const Physics *physics) : p(physics) {}
    void AddHit(const JPH::ShapeCastResult &r) override {
        const Slot &s = p->slots[r.mBodyID2.GetIndex()];
        if (r.mFraction < best || (r.mFraction == best && s.id < id)) {
            best = r.mFraction;
            id = s.id; // 0 for the ground, which is nothing to pick up
            UpdateEarlyOutFraction(std::nextafter(r.GetEarlyOutFraction(), 10.0f));
        }
    }
};

} // namespace

uint64_t physics_look(Physics *p, const Position &from, const float d[3], float reach,
                      float radius) {
    if (!zone_is_awake(p, from.cell[0], from.cell[2]))
        return objects_ray(p->o, from, d, reach, radius).id;
    const JPH::SphereShape ball(radius);
    ball.SetEmbedded();
    const JPH::RShapeCast cast(&ball, JPH::Vec3::sReplicate(1),
                               JPH::RMat44::sTranslation(to_jolt(p, from)),
                               JPH::Vec3(d[0], d[1], d[2]) * reach);
    Nearest n(p);
    p->system->GetNarrowPhaseQueryNoLock().CastShape(cast, {}, to_jolt(p, from), n);
    return n.id;
}

PhysicsStats physics_stats(const Physics *p) {
    PhysicsStats s = p->stats;
    for (uint32_t i = 0; i < p->highest; i++) {
        s.bodies += p->slots[i].is != Is::nothing;
        s.ground += p->slots[i].is == Is::ground;
        s.fixed += p->slots[i].is == Is::fixed;
        s.moving += p->slots[i].is == Is::moving;
    }
    s.memory = memory_held.load();
    return s;
}

size_t physics_save(const Physics *p, void *out, size_t room) {
    Recorder r;
    r.out = static_cast<unsigned char *>(out);
    r.room = room;
    const SavedHeader h{0x4c575048,    p->highest, p->free_count,        p->zone_count,
                        p->tile_count, p->sweep,   p->wake_count.load(), p->o->tick};
    r.Write(h);
    r.WriteBytes(p->slots, sizeof(Slot) * p->highest);
    r.WriteBytes(p->free_slots, size_t{4} * p->free_count);
    r.WriteBytes(p->zones, sizeof(Zone) * p->zone_count);
    r.WriteBytes(p->tiles, sizeof(Zone) * p->tile_count);
    r.WriteBytes(p->wakes, sizeof(Wake) * h.wake_count);
    for (const auto &c : p->people) {
        r.Write(static_cast<uint32_t>(c != nullptr));
        if (c)
            c->SaveState(r);
    }
    p->system->SaveState(r);
    return r.at;
}

bool physics_restore(Physics *p, const void *in, size_t bytes) {
    Recorder r;
    r.in = static_cast<const unsigned char *>(in);
    r.room = bytes;
    SavedHeader h{};
    r.Read(h);
    // What comes from a file or a network is not trusted.
    if (r.failed || h.magic != 0x4c575048 || h.highest > p->limits.bodies ||
        h.free_count > p->limits.bodies || h.zone_count > p->max_zones ||
        h.tile_count > p->max_tiles || h.wake_count > p->max_wakes)
        return false;
    clear(p);
    r.ReadBytes(p->slots, sizeof(Slot) * h.highest);
    r.ReadBytes(p->free_slots, size_t{4} * h.free_count);
    r.ReadBytes(p->zones, sizeof(Zone) * h.zone_count);
    r.ReadBytes(p->tiles, sizeof(Zone) * h.tile_count);
    r.ReadBytes(p->wakes, sizeof(Wake) * h.wake_count);
    p->highest = h.highest;
    p->free_count = h.free_count;
    p->zone_count = h.zone_count;
    p->tile_count = h.tile_count;
    p->sweep = h.sweep;
    p->wake_count.store(h.wake_count);
    p->o->tick = h.spare;
    p->attended_count = 0;
    bool ok = !r.failed;
    for (uint32_t i = 0; ok && i < p->free_count; i++)
        ok = p->free_slots[i] < p->limits.bodies;
    for (uint32_t s = 0; s < p->highest; s++) {
        Slot &slot = p->slots[s];
        bool made = slot.is == Is::nothing;
        if (ok && slot.is == Is::ground)
            made = make_tile(p, s);
        else if (ok && slot.is == Is::moving) {
            const Loose *l = objects_loose(p->o, slot.id, false);
            made = l && make_body(p, s, l->position, l->rotation, l->kind_scale, false);
        } else if (ok && slot.is == Is::fixed) {
            int32_t x, z;
            uint32_t block, i;
            objects_home(slot.id, &x, &z);
            objects_cell(p->o, x, z);
            if (objects_slot(p->o, slot.id, &block, &i)) {
                const Block &b = p->o->blocks[block];
                Position at = {{x, 0, z}, {b.x[i], 0, b.z[i]}};
                lw_set_height(&at, b.y[i]);
                made = make_body(p, s, at, b.rotation[i], b.kind_scale[i], false);
            }
        }
        if (!made) {
            slot = {};
            ok = false;
        } else if (slot.is == Is::fixed || slot.is == Is::moving)
            table_add(p, s);
    }
    for (uint32_t i = 0; ok && i < LW_MAX_PLAYERS; i++) {
        uint32_t there = 0;
        r.Read(there);
        p->people[i] = nullptr;
        if (there && !r.failed) {
            make_person(p, i);
            p->people[i]->RestoreState(r);
        }
    }
    return ok && !r.failed && p->system->RestoreState(r) && !r.failed;
}

} // namespace lw
