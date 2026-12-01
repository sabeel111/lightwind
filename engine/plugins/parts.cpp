#include "content/content.h"
#include "objects/shapes.h"
#include "plugins/plugins.h"

#include "parts_ps.h"
#include "parts_vs.h"

namespace lw {
namespace {

// What a game draws itself with. See LwPart in engine/game/game.h.
struct Part {
    float place[4], rotation[4], size[4], color[4];
};

struct Parts {
    Buffer vertices, indices, instances[frames_in_flight];
    VkPipeline pipeline = VK_NULL_HANDLE;
    uint32_t first_vertex[shape_count], first_index[shape_count], index_count[shape_count];
    uint32_t first[shape_count], count[shape_count]; // instances, grouped by shape
};

bool create(Engine *e, void **state) {
    auto *p = new Parts{};
    *state = p;
    if (!buffer_create(&e->gpu, &p->vertices, sizeof(ShapeVertex) * shape_vertices * shape_count,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host) ||
        !buffer_create(&e->gpu, &p->indices, uint64_t{2} * shape_indices * shape_count,
                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT, Place::host))
        return false;
    for (Buffer &b : p->instances)
        if (!buffer_create(&e->gpu, &b, sizeof(Part) * LW_MAX_PARTS,
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host))
            return false;
    uint32_t vertex = 0, index = 0;
    for (uint32_t s = 0; s < shape_count; s++) {
        uint32_t vertices, indices;
        shape_mesh(static_cast<Shape>(s), false,
                   static_cast<ShapeVertex *>(p->vertices.mapped) + vertex, &vertices,
                   static_cast<uint16_t *>(p->indices.mapped) + index, &indices);
        p->first_vertex[s] = vertex;
        p->first_index[s] = index;
        p->index_count[s] = indices;
        vertex += vertices;
        index += indices;
    }
    return engine_draw(
        e, &p->pipeline,
        {parts_vs_spv, parts_ps_spv, sizeof parts_vs_spv, sizeof parts_ps_spv, true});
}

void destroy(Engine *e, void *state) {
    auto *p = static_cast<Parts *>(state);
    buffer_destroy(&e->gpu, &p->vertices);
    buffer_destroy(&e->gpu, &p->indices);
    for (Buffer &b : p->instances)
        buffer_destroy(&e->gpu, &b);
    vkDestroyPipeline(e->device->device, p->pipeline, nullptr);
    delete p;
}

void update(Engine *e, void *state, FrameContext *f) {
    auto *p = static_cast<Parts *>(state);
    auto *out = static_cast<Part *>(p->instances[f->slot].mapped);
    const uint32_t total = e->part_count < LW_MAX_PARTS ? e->part_count : LW_MAX_PARTS;
    uint32_t n = 0;
    for (uint32_t s = 0; s < shape_count; s++) {
        p->first[s] = n;
        for (uint32_t i = 0; i < total; i++) {
            const LwPart &a = e->parts[i];
            if (a.shape != s)
                continue;
            const int32_t *cell = f->camera->position.cell;
            out[n++] = {{position_from(a.position, cell, 0), lw_height(&a.position),
                         position_from(a.position, cell, 2), a.glow},
                        {a.rotation[0], a.rotation[1], a.rotation[2], a.rotation[3]},
                        {a.size[0], a.size[1], a.size[2], 0},
                        {a.color[0], a.color[1], a.color[2], 0}};
        }
        p->count[s] = n - p->first[s];
    }
}

void draw(Engine *e, void *state, FrameContext *f) {
    auto *p = static_cast<Parts *>(state);
    const PushData push{
        f->data_address, p->instances[f->slot].address, p->vertices.address, 0, {}, {}};
    engine_push(e, f->cmd, &push, sizeof push);
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p->pipeline);
    vkCmdBindIndexBuffer(f->cmd, p->indices.buffer, 0, VK_INDEX_TYPE_UINT16);
    for (uint32_t s = 0; s < shape_count; s++)
        if (p->count[s])
            vkCmdDrawIndexed(f->cmd, p->index_count[s], p->count[s], p->first_index[s],
                             static_cast<int32_t>(p->first_vertex[s]), p->first[s]);
}

} // namespace

const Plugin plugin_parts{"parts",
                          res_atmosphere | res_terrain | res_shadow,
                          res_scene,
                          0.5f,
                          uint64_t{1} << 20,
                          create,
                          destroy,
                          update,
                          draw,
                          nullptr};

} // namespace lw
