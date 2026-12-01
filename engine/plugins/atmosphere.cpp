#include "plugins/plugins.h"

#include "sky_aerial.h"
#include "sky_draw_ps.h"
#include "sky_draw_vs.h"
#include "sky_multi.h"
#include "sky_transmittance.h"
#include "sky_view.h"

namespace lw {
namespace {

constexpr uint32_t tables = 4;
struct Atmosphere {
    Image images[tables]; // transmittance, multiple scattering, sky view, aerial
    uint32_t sampled[tables], storage[tables];
    VkPipeline compute[tables] = {}, sky = VK_NULL_HANDLE;
    bool fixed_done = false; // the first two tables never change
};
constexpr uint32_t extent[tables][3] = {{256, 64, 1}, {32, 32, 1}, {256, 144, 1}, {32, 32, 32}};
constexpr uint32_t group[tables][3] = {{8, 8, 1}, {8, 8, 1}, {8, 8, 1}, {4, 4, 4}};

bool create(Engine *e, void **state) {
    auto *a = new Atmosphere;
    *state = a;
    for (uint32_t i = 0; i < tables; i++) {
        ImageInfo info{color_format,
                       extent[i][0],
                       extent[i][1],
                       extent[i][2],
                       1,
                       VK_SAMPLE_COUNT_1_BIT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
        if (!image_create(&e->gpu, &a->images[i], info))
            return false;
        a->sampled[i] = engine_sampled(e, a->images[i].view);
        a->storage[i] = engine_storage(e, a->images[i].view);
    }
    VkCommandBuffer cmd = engine_once_begin(e);
    for (const Image &i : a->images)
        image_barrier(cmd, i.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0,
                      VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    return engine_once_end(e) &&
           engine_compute(e, &a->compute[0], sky_transmittance_spv, sizeof sky_transmittance_spv) &&
           engine_compute(e, &a->compute[1], sky_multi_spv, sizeof sky_multi_spv) &&
           engine_compute(e, &a->compute[2], sky_view_spv, sizeof sky_view_spv) &&
           engine_compute(e, &a->compute[3], sky_aerial_spv, sizeof sky_aerial_spv) &&
           engine_draw(e, &a->sky,
                       {sky_draw_vs_spv, sky_draw_ps_spv, sizeof sky_draw_vs_spv,
                        sizeof sky_draw_ps_spv, false});
}

void destroy(Engine *e, void *state) {
    auto *a = static_cast<Atmosphere *>(state);
    for (Image &i : a->images)
        image_destroy(&e->gpu, &i);
    for (VkPipeline p : a->compute)
        vkDestroyPipeline(e->device->device, p, nullptr);
    vkDestroyPipeline(e->device->device, a->sky, nullptr);
    delete a;
}

void update(Engine *e, void *state, FrameContext *f) {
    auto *a = static_cast<Atmosphere *>(state);
    for (uint32_t i = 0; i < tables; i++)
        f->data->atmosphere[i] = a->sampled[i];
    engine_compute_barrier(f->cmd);
    // The frame in flight before this one may still read the tables.
    VkMemoryBarrier2 m{};
    m.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    m.srcStageMask =
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    m.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    m.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo d{};
    d.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &m;
    vkCmdPipelineBarrier2(f->cmd, &d);
    for (uint32_t i = a->fixed_done ? 2 : 0; i < tables; i++) {
        const PushData push{f->data_address, 0, 0, 0, {a->storage[i], 0, 0, 0}, {}};
        engine_push(e, f->cmd, &push, sizeof push);
        vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, a->compute[i]);
        vkCmdDispatch(f->cmd, extent[i][0] / group[i][0], extent[i][1] / group[i][1],
                      extent[i][2] / group[i][2]);
        if (i != 2)
            engine_compute_barrier(f->cmd);
    }
    a->fixed_done = true;
}

void draw(Engine *e, void *state, FrameContext *f) {
    auto *a = static_cast<Atmosphere *>(state);
    const PushData push{f->data_address, 0, 0, 0, {}, {}};
    engine_push(e, f->cmd, &push, sizeof push);
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, a->sky);
    vkCmdDraw(f->cmd, 3, 1, 0, 0);
}

} // namespace

const Plugin plugin_atmosphere{"atmosphere",
                               0,
                               res_atmosphere | res_scene,
                               1.5f,
                               uint64_t{4} << 20,
                               create,
                               destroy,
                               update,
                               draw,
                               nullptr};

} // namespace lw
