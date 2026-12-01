#include "plugins/plugins.h"

#include "tonemap.h"

namespace lw {
namespace {

struct Tonemap {
    VkPipeline pipeline = VK_NULL_HANDLE;
};

bool create(Engine *e, void **state) {
    auto *t = new Tonemap;
    *state = t;
    return engine_compute(e, &t->pipeline, tonemap_spv, sizeof tonemap_spv);
}

void destroy(Engine *e, void *state) {
    auto *t = static_cast<Tonemap *>(state);
    vkDestroyPipeline(e->device->device, t->pipeline, nullptr);
    delete t;
}

void update(Engine *e, void *state, FrameContext *f) {
    const PushData push{f->data_address, 0, 0, 0, {e->output_index, 0, 0, 0}, {}};
    engine_push(e, f->cmd, &push, sizeof push);
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                      static_cast<Tonemap *>(state)->pipeline);
    vkCmdDispatch(f->cmd, (e->width + 7) / 8, (e->height + 7) / 8, 1);
}

} // namespace

const Plugin plugin_tonemap{"tonemap", res_scene, res_output, 1.0f,    0,
                            create,    destroy,   update,     nullptr, nullptr};

} // namespace lw
