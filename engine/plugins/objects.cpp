#include "content/content.h"
#include "plugins/plugins.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "objects_cull.h"
#include "objects_draw_ps.h"
#include "objects_draw_vs.h"

namespace lw {
namespace {

// Mirrors the shader's constants.
constexpr uint32_t meshes = 8, region = 131072;
constexpr uint32_t upload_blocks = 1024; // each frame
constexpr uint32_t loose_blocks = 256;   // touched objects near the camera, packed into blocks
constexpr int32_t view_cells = 20;       // 1280 m
constexpr uint32_t collect_cells = 32;   // each frame: copying them in is what it costs here

struct Tables {
    VkDeviceAddress blocks, kinds, visible, instances, commands, vertices;
    int32_t camera_cell[4];
};

struct Look {
    float size[4], colors[2][4];
};

struct Mesh {
    uint32_t first_index, index_count, first_vertex;
};

struct Vertex {
    float p[4], n[4];
};

struct Drawn {
    Buffer blocks, kinds, instances, commands, vertices, indices;
    Buffer upload[frames_in_flight], visible[frames_in_flight], tables[frames_in_flight], initial;
    uint32_t *copied = nullptr; // the version of each block that the GPU has
    Mesh mesh[meshes] = {};
    VkPipeline cull = VK_NULL_HANDLE, pipeline = VK_NULL_HANDLE;
    uint32_t visible_count = 0, lit = UINT32_MAX;                  // which one to light up
    int32_t order[(view_cells * 2 + 1) * (view_cells * 2 + 1)][2]; // cells, nearest first
    uint32_t order_count = 0;
};

// Shapes are made here, about one metre across, and scaled by their kind.
struct Builder {
    Vertex *v;
    uint16_t *i;
    uint32_t vertices = 0, indices = 0, base = 0;
    uint16_t add(float x, float y, float z, float nx, float ny, float nz) {
        v[vertices] = {{x, y, z, 1}, {nx, ny, nz, 0}};
        return static_cast<uint16_t>(vertices++ - base);
    }
    void triangle(uint16_t a, uint16_t b, uint16_t c) {
        i[indices++] = a;
        i[indices++] = b;
        i[indices++] = c;
    }
};

void ball(Builder *b, int rings, int sides, float bump) {
    for (int r = 0; r <= rings; r++)
        for (int s = 0; s <= sides; s++) {
            const float a = 3.14159265f * static_cast<float>(r) / static_cast<float>(rings);
            const int wrapped = r == 0 || r == rings ? 0 : s % sides;
            const float t = 6.2831853f * static_cast<float>(wrapped) / static_cast<float>(sides);
            const float x = std::sin(a) * std::cos(t), y = std::cos(a),
                        z = std::sin(a) * std::sin(t);
            const float l = .5f * (1 - bump +
                                   bump * std::sin(x * 5.1f + 1) * std::sin(y * 4.3f + 2) *
                                       std::sin(z * 5.7f + .5f));
            b->add(x * l, y * l, z * l, x, y, z);
        }
    for (int r = 0; r < rings; r++)
        for (int s = 0; s < sides; s++) {
            const auto k = static_cast<uint16_t>(r * (sides + 1) + s);
            const auto down = static_cast<uint16_t>(k + sides + 1);
            b->triangle(k, static_cast<uint16_t>(k + 1), down);
            b->triangle(static_cast<uint16_t>(k + 1), static_cast<uint16_t>(down + 1), down);
        }
}

void box(Builder *b) {
    for (int axis = 0; axis < 3; axis++)
        for (const float side : {-1.0f, 1.0f}) {
            uint16_t corner[4];
            for (int k = 0; k < 4; k++) {
                float p[3], n[3] = {0, 0, 0};
                n[axis] = side;
                p[axis] = side * .5f;
                p[(axis + 1) % 3] = k & 1 ? .5f : -.5f;
                p[(axis + 2) % 3] = k & 2 ? .5f : -.5f;
                corner[k] = b->add(p[0], p[1], p[2], n[0], n[1], n[2]);
            }
            b->triangle(corner[0], corner[1], corner[2]);
            b->triangle(corner[1], corner[3], corner[2]);
        }
}

// Lies along x.
void log_shape(Builder *b, int sides) {
    for (int s = 0; s <= sides; s++) {
        const float t = 6.2831853f * static_cast<float>(s) / static_cast<float>(sides);
        for (const float x : {-.5f, .5f}) {
            b->add(x, std::cos(t) * .5f, std::sin(t) * .5f, 0, std::cos(t), std::sin(t));
            b->add(x, std::cos(t) * .5f, std::sin(t) * .5f, x * 2, 0, 0);
        }
    }
    for (int s = 0; s < sides; s++) {
        const auto k = static_cast<uint16_t>(s * 4), n = static_cast<uint16_t>(k + 4);
        b->triangle(k, n, static_cast<uint16_t>(k + 2));
        b->triangle(n, static_cast<uint16_t>(n + 2), static_cast<uint16_t>(k + 2));
        b->triangle(1, static_cast<uint16_t>(k + 1), static_cast<uint16_t>(n + 1));
        b->triangle(3, static_cast<uint16_t>(k + 3), static_cast<uint16_t>(n + 3));
    }
}

bool make_meshes(Engine *e, Drawn *d) {
    constexpr uint32_t most_vertices = 1024, most_indices = 4096;
    if (!buffer_create(&e->gpu, &d->vertices, most_vertices * sizeof(Vertex),
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host) ||
        !buffer_create(&e->gpu, &d->indices, most_indices * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                       Place::host))
        return false;
    Builder b{static_cast<Vertex *>(d->vertices.mapped),
              static_cast<uint16_t *>(d->indices.mapped)};
    for (uint32_t m = 0; m < meshes; m++) {
        const bool far = m & 1;
        const uint32_t first = b.indices;
        b.base = b.vertices;
        switch (static_cast<Shape>(m / 2)) {
        case Shape::rock:
            ball(&b, far ? 3 : 6, far ? 5 : 9, .22f);
            break;
        case Shape::box:
            box(&b);
            break;
        case Shape::log:
            log_shape(&b, far ? 4 : 8);
            break;
        case Shape::bush:
            ball(&b, far ? 3 : 7, far ? 5 : 11, .30f);
            break;
        }
        d->mesh[m] = {first, b.indices - first, b.base};
    }
    return true;
}

bool create(Engine *e, void **state) {
    auto *d = new Drawn;
    *state = d;
    const Objects &o = e->content->objects;
    d->copied = new uint32_t[o.block_count];
    std::memset(d->copied, 0xff, size_t{o.block_count} * 4);
    constexpr VkBufferUsageFlags store = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                 to = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const uint64_t blocks = uint64_t{o.block_count + loose_blocks} * sizeof(Block);
    if (!buffer_create(&e->gpu, &d->blocks, blocks, store | to, Place::device) ||
        !buffer_create(&e->gpu, &d->kinds, max_kinds * sizeof(Look), store, Place::host) ||
        !buffer_create(&e->gpu, &d->instances, uint64_t{meshes} * region * 4, store,
                       Place::device) ||
        !buffer_create(&e->gpu, &d->commands, meshes * 20,
                       store | to | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, Place::device) ||
        !buffer_create(&e->gpu, &d->initial, meshes * 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       Place::host) ||
        !make_meshes(e, d))
        return false;
    for (uint32_t i = 0; i < frames_in_flight; i++)
        if (!buffer_create(&e->gpu, &d->upload[i],
                           uint64_t{upload_blocks + loose_blocks} * sizeof(Block),
                           VK_BUFFER_USAGE_TRANSFER_SRC_BIT, Place::host) ||
            !buffer_create(&e->gpu, &d->visible[i], uint64_t{o.block_count + loose_blocks} * 4,
                           store, Place::host) ||
            !buffer_create(&e->gpu, &d->tables[i], sizeof(Tables), store, Place::host))
            return false;
    auto *look = static_cast<Look *>(d->kinds.mapped);
    for (uint32_t k = 0; k < e->content->kinds.count; k++) {
        const Kind &kind = e->content->kinds.kinds[k];
        for (int i = 0; i < 3; i++) {
            look[k].size[i] = kind.size[i];
            look[k].colors[0][i] = kind.color[0][i];
            look[k].colors[1][i] = kind.color[1][i];
        }
        look[k].size[3] = static_cast<float>(kind.shape);
    }
    auto *c = static_cast<VkDrawIndexedIndirectCommand *>(d->initial.mapped);
    for (uint32_t m = 0; m < meshes; m++)
        c[m] = {d->mesh[m].index_count, 0, d->mesh[m].first_index,
                static_cast<int32_t>(d->mesh[m].first_vertex), m * region};
    for (int32_t z = -view_cells; z <= view_cells; z++)
        for (int32_t x = -view_cells; x <= view_cells; x++)
            if (x * x + z * z <= view_cells * view_cells) {
                d->order[d->order_count][0] = x;
                d->order[d->order_count++][1] = z;
            }
    // An insertion sort: once, at the start, over 1300 cells.
    for (uint32_t i = 1; i < d->order_count; i++)
        for (uint32_t k = i; k > 0; k--) {
            int32_t *a = d->order[k - 1], *b = d->order[k];
            if (a[0] * a[0] + a[1] * a[1] <= b[0] * b[0] + b[1] * b[1])
                break;
            std::swap(a[0], b[0]);
            std::swap(a[1], b[1]);
        }
    return engine_compute(e, &d->cull, objects_cull_spv, sizeof objects_cull_spv) &&
           engine_draw(e, &d->pipeline,
                       {objects_draw_vs_spv, objects_draw_ps_spv, sizeof objects_draw_vs_spv,
                        sizeof objects_draw_ps_spv, true});
}

void destroy(Engine *e, void *state) {
    auto *d = static_cast<Drawn *>(state);
    for (Buffer *b : {&d->blocks, &d->kinds, &d->instances, &d->commands, &d->vertices, &d->indices,
                      &d->initial})
        buffer_destroy(&e->gpu, b);
    for (uint32_t i = 0; i < frames_in_flight; i++)
        for (Buffer *b : {&d->upload[i], &d->visible[i], &d->tables[i]})
            buffer_destroy(&e->gpu, b);
    vkDestroyPipeline(e->device->device, d->cull, nullptr);
    vkDestroyPipeline(e->device->device, d->pipeline, nullptr);
    delete[] d->copied;
    delete d;
}

// The sides of the view, and its back. A box is tested by the corner that is furthest inside.
struct View {
    float plane[5][4];
};

View view_of(const FrameData *f) {
    View v;
    for (int p = 0; p < 5; p++)
        for (int k = 0; k < 4; k++)
            v.plane[p][k] =
                p == 4 ? f->view_proj[3][k]
                       : f->view_proj[3][k] + (p & 1 ? -1.0f : 1.0f) * f->view_proj[p / 2][k];
    return v;
}

// Whether a column of the world can be on screen. x and z are from the camera's cell.
bool on_screen(const View &v, float x, float z, float low, float high, float margin) {
    for (const float *p : v.plane) {
        const float ex = p[0] > 0 ? x + cell_size + margin : x - margin;
        const float ez = p[2] > 0 ? z + cell_size + margin : z - margin;
        if (p[0] * ex + p[1] * (p[1] > 0 ? high : low) + p[2] * ez + p[3] < 0)
            return false;
    }
    return true;
}

// Packs touched objects near the camera into blocks of their own, past the cached ones.
uint32_t gather_loose(const Objects &o, const Position &eye, uint64_t highlight, Block *out,
                      uint32_t *lit) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < o.loose_count && n < loose_blocks * block_objects; i++) {
        const Loose &l = o.loose[i];
        const int32_t dx = l.position.cell[0] - eye.cell[0], dz = l.position.cell[2] - eye.cell[2];
        if (l.removed || dx < -view_cells || dx > view_cells || dz < -view_cells || dz > view_cells)
            continue;
        Block &b = out[n / block_objects];
        const uint32_t s = n % block_objects;
        if (s == 0) {
            std::memset(&b, 0, sizeof b);
            b.cell[0] = eye.cell[0];
            b.cell[1] = eye.cell[2];
        }
        b.x[s] = static_cast<float>(dx) * cell_size + l.position.local[0];
        b.y[s] = lw_height(&l.position);
        b.z[s] = static_cast<float>(dz) * cell_size + l.position.local[2];
        b.radius[s] = o.kinds->kinds[l.kind_scale & 0xffff].radius *
                      static_cast<float>(l.kind_scale >> 16) / 4096;
        b.rotation[s] = l.rotation;
        b.kind_scale[s] = l.kind_scale;
        b.alive |= 1u << s;
        if (l.id == highlight)
            *lit = o.block_count * block_objects + n;
        n++;
    }
    return (n + block_objects - 1) / block_objects;
}

void update(Engine *e, void *state, FrameContext *f) {
    auto *d = static_cast<Drawn *>(state);
    Objects &o = const_cast<Content *>(e->content)->objects; // its cache, never its truth
    const Position &eye = f->camera->position;
    auto *visible = static_cast<uint32_t *>(d->visible[f->slot].mapped);
    auto *staging = static_cast<Block *>(d->upload[f->slot].mapped);
    VkBufferCopy copies[upload_blocks + 1];
    uint32_t copy_count = 0;
    d->visible_count = 0;
    if (!o.kinds->count)
        return;
    const View view = view_of(f->data);
    const float lowest = e->content->world.low, highest = lowest + e->content->world.range;
    const bool patient = f->frame == 0 || e->wait_for_loading;
    objects_collect(&o, collect_cells);
    if (patient) { // so that captures are repeatable
        int32_t missing[(view_cells * 2 + 1) * (view_cells * 2 + 1)][2];
        uint32_t n = 0;
        for (uint32_t i = 0; i < d->order_count; i++) {
            const int32_t x = eye.cell[0] + d->order[i][0], z = eye.cell[2] + d->order[i][1];
            if (!objects_cell_loaded(&o, x, z) &&
                on_screen(view, static_cast<float>(d->order[i][0]) * cell_size,
                          static_cast<float>(d->order[i][1]) * cell_size, lowest, highest,
                          o.widest)) {
                missing[n][0] = x;
                missing[n++][1] = z;
            }
        }
        objects_load_all(&o, missing, n);
    }
    bool room = true;
    for (uint32_t i = 0; i < d->order_count; i++) {
        const int32_t x = eye.cell[0] + d->order[i][0], z = eye.cell[2] + d->order[i][1];
        const float fx = static_cast<float>(d->order[i][0]) * cell_size,
                    fz = static_cast<float>(d->order[i][1]) * cell_size;
        // Nearby cells stay ready whichever way the camera turns.
        const bool seen = on_screen(view, fx, fz, lowest, highest, o.widest);
        const bool close = std::abs(d->order[i][0]) < 4 && std::abs(d->order[i][1]) < 4;
        if (!seen && !close)
            continue;
        if (!patient && !objects_cell_loaded(&o, x, z)) {
            room = room && objects_request(&o, x, z); // nearest first
            continue;
        }
        for (uint32_t b = objects_cell(&o, x, z); b != no_block; b = o.blocks[b].next) {
            const Block &k = o.blocks[b];
            if (!on_screen(view, fx, fz, k.low, k.high, o.widest))
                continue;
            if (d->copied[b] != o.version[b]) {
                if (copy_count == upload_blocks)
                    continue;
                staging[copy_count] = k;
                copies[copy_count] = {copy_count * sizeof(Block), b * sizeof(Block), sizeof(Block)};
                copy_count++;
                d->copied[b] = o.version[b];
            }
            visible[d->visible_count++] = b;
        }
    }
    d->lit = UINT32_MAX;
    const uint32_t loose = gather_loose(o, eye, e->highlight, staging + upload_blocks, &d->lit);
    for (uint32_t i = 0; i < loose; i++)
        visible[d->visible_count++] = o.block_count + i;
    if (loose)
        copies[copy_count++] = {uint64_t{upload_blocks} * sizeof(Block),
                                uint64_t{o.block_count} * sizeof(Block),
                                uint64_t{loose} * sizeof(Block)};
    auto *t = static_cast<Tables *>(d->tables[f->slot].mapped);
    *t = {d->blocks.address,
          d->kinds.address,
          d->visible[f->slot].address,
          d->instances.address,
          d->commands.address,
          d->vertices.address,
          {eye.cell[0], eye.cell[1], eye.cell[2], 0}};

    auto wait = [&](VkPipelineStageFlags2 from, VkAccessFlags2 wrote, VkPipelineStageFlags2 until,
                    VkAccessFlags2 reads) {
        VkMemoryBarrier2 m{};
        m.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        m.srcStageMask = from;
        m.srcAccessMask = wrote;
        m.dstStageMask = until;
        m.dstAccessMask = reads;
        VkDependencyInfo i{};
        i.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        i.memoryBarrierCount = 1;
        i.pMemoryBarriers = &m;
        vkCmdPipelineBarrier2(f->cmd, &i);
    };
    constexpr VkPipelineStageFlags2 readers = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                              VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    wait(readers, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
         VK_ACCESS_2_TRANSFER_WRITE_BIT);
    if (copy_count)
        vkCmdCopyBuffer(f->cmd, d->upload[f->slot].buffer, d->blocks.buffer, copy_count, copies);
    const VkBufferCopy all{0, 0, meshes * 20};
    vkCmdCopyBuffer(f->cmd, d->initial.buffer, d->commands.buffer, 1, &all);
    wait(VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, readers,
         VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    if (d->visible_count) {
        const PushData push{f->data_address, d->tables[f->slot].address, 0, 0, {}, {}};
        engine_push(e, f->cmd, &push, sizeof push);
        vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, d->cull);
        vkCmdDispatch(f->cmd, d->visible_count, 1, 1);
    }
    wait(VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, readers,
         VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
}

void draw(Engine *e, void *state, FrameContext *f) {
    auto *d = static_cast<Drawn *>(state);
    if (!d->visible_count)
        return;
    uint32_t lit = d->lit, block, slot;
    if (objects_slot(&e->content->objects, e->highlight, &block, &slot))
        lit = block * block_objects + slot;
    const PushData push{f->data_address, d->tables[f->slot].address, 0, 0, {lit, 0, 0, 0}, {}};
    engine_push(e, f->cmd, &push, sizeof push);
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipeline);
    vkCmdBindIndexBuffer(f->cmd, d->indices.buffer, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(f->cmd, d->commands.buffer, 0, meshes, 20);
}

} // namespace

const Plugin plugin_objects{"objects",
                            res_atmosphere | res_terrain | res_shadow,
                            res_scene,
                            3.0f,
                            uint64_t{128} << 20,
                            create,
                            destroy,
                            update,
                            draw,
                            nullptr};

} // namespace lw
