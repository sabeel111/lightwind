#include "engine/engine.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace lw {
namespace {

constexpr uint64_t gpu_timeout_ns = 5'000'000'000;
constexpr uint32_t max_images = 64;
constexpr uint32_t push_bytes = 128; // what every device supports
constexpr uint32_t stamps = 2 + max_plugins * 4;

bool make_layout(Engine *e) {
    VkDevice d = e->device->device;
    for (int i = 0; i < 2; i++) {
        VkSamplerCreateInfo s{};
        s.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        s.magFilter = s.minFilter = VK_FILTER_LINEAR;
        s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        s.addressModeU = s.addressModeV = s.addressModeW =
            i ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        s.maxLod = VK_LOD_CLAMP_NONE;
        s.anisotropyEnable = e->device->anisotropy > 1;
        s.maxAnisotropy = e->device->anisotropy;
        if (vkCreateSampler(d, &s, nullptr, &e->samplers[i]) != VK_SUCCESS)
            return false;
    }
    const VkDescriptorSetLayoutBinding bindings[3] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, max_images, VK_SHADER_STAGE_ALL, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, max_images, VK_SHADER_STAGE_ALL, nullptr},
        {2, VK_DESCRIPTOR_TYPE_SAMPLER, 2, VK_SHADER_STAGE_ALL, e->samplers}};
    const VkDescriptorBindingFlags flags[3] = {VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT,
                                               VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT, 0};
    VkDescriptorSetLayoutBindingFlagsCreateInfo f{};
    f.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    f.bindingCount = 3;
    f.pBindingFlags = flags;
    VkDescriptorSetLayoutCreateInfo l{};
    l.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    l.pNext = &f;
    l.bindingCount = 3;
    l.pBindings = bindings;
    const VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, max_images},
                                           {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, max_images},
                                           {VK_DESCRIPTOR_TYPE_SAMPLER, 2}};
    VkDescriptorPoolCreateInfo p{};
    p.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    p.maxSets = 1;
    p.poolSizeCount = 3;
    p.pPoolSizes = sizes;
    if (vkCreateDescriptorSetLayout(d, &l, nullptr, &e->set_layout) != VK_SUCCESS ||
        vkCreateDescriptorPool(d, &p, nullptr, &e->pool) != VK_SUCCESS)
        return false;
    VkDescriptorSetAllocateInfo a{};
    a.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    a.descriptorPool = e->pool;
    a.descriptorSetCount = 1;
    a.pSetLayouts = &e->set_layout;
    const VkPushConstantRange range{VK_SHADER_STAGE_ALL, 0, push_bytes};
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &e->set_layout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    return vkAllocateDescriptorSets(d, &a, &e->set) == VK_SUCCESS &&
           vkCreatePipelineLayout(d, &pl, nullptr, &e->layout) == VK_SUCCESS;
}

void write_descriptor(Engine *e, uint32_t binding, uint32_t index, VkImageView view) {
    const VkDescriptorImageInfo i{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = e->set;
    w.dstBinding = binding;
    w.dstArrayElement = index;
    w.descriptorCount = 1;
    w.descriptorType =
        binding ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    w.pImageInfo = &i;
    vkUpdateDescriptorSets(e->device->device, 1, &w, 0, nullptr);
}

bool make_targets(Engine *e) {
    const uint32_t w = e->width, h = e->height;
    ImageInfo color{color_format, w, h, 1, 1, scene_samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
    ImageInfo depth{depth_format,
                    w,
                    h,
                    1,
                    1,
                    scene_samples,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT};
    ImageInfo resolved{color_format,
                       w,
                       h,
                       1,
                       1,
                       VK_SAMPLE_COUNT_1_BIT,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
    ImageInfo output{output_format,
                     w,
                     h,
                     1,
                     1,
                     VK_SAMPLE_COUNT_1_BIT,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    if (!image_create(&e->gpu, &e->color_ms, color) ||
        !image_create(&e->gpu, &e->depth_ms, depth) ||
        !image_create(&e->gpu, &e->color, resolved) || !image_create(&e->gpu, &e->output, output))
        return false;
    write_descriptor(e, 0, e->color_index, e->color.view);
    write_descriptor(e, 1, e->output_index, e->output.view);
    return true;
}

void drop_targets(Engine *e) {
    for (Image *i : {&e->color_ms, &e->depth_ms, &e->color, &e->output})
        image_destroy(&e->gpu, i);
}

bool make_frames(Engine *e) {
    VkDevice d = e->device->device;
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(e->device->physical, &props);
    e->tick_ms = static_cast<double>(props.limits.timestampPeriod) / 1e6;
    VkQueryPoolCreateInfo q{};
    q.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    q.queryType = VK_QUERY_TYPE_TIMESTAMP;
    q.queryCount = stamps * frames_in_flight;
    if (vkCreateQueryPool(d, &q, nullptr, &e->queries) != VK_SUCCESS)
        return false;
    for (uint32_t i = 0; i < frames_in_flight; i++) {
        VkCommandPoolCreateInfo p{};
        p.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        p.queueFamilyIndex = e->device->queue_family;
        VkFenceCreateInfo f{};
        f.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        f.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vkCreateCommandPool(d, &p, nullptr, &e->command_pools[i]) != VK_SUCCESS ||
            vkCreateFence(d, &f, nullptr, &e->fences[i]) != VK_SUCCESS)
            return false;
        VkCommandBufferAllocateInfo a{};
        a.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        a.commandPool = e->command_pools[i];
        a.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        a.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(d, &a, &e->commands[i]) != VK_SUCCESS ||
            !buffer_create(&e->gpu, &e->frame_data[i], sizeof(FrameData),
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host))
            return false;
    }
    return true;
}

// Reversed depth with an infinite far plane: 1 at the near plane, 0 at infinity.
void fill_frame(Engine *e, const Camera &c, FrameData *f) {
    constexpr float near = 0.3f, half_fov = 0.5236f;
    const float cy = std::cos(c.yaw), sy = std::sin(c.yaw), cp = std::cos(c.pitch),
                sp = std::sin(c.pitch);
    const float right[3] = {cy, 0, sy}, forward[3] = {sy * cp, sp, -cy * cp},
                up[3] = {-sy * sp, cp, cy * sp};
    const float ty = std::tan(half_fov),
                tx = ty * static_cast<float>(e->width) / static_cast<float>(e->height);
    auto dot = [&](const float *v) {
        return v[0] * c.position[0] + v[1] * c.position[1] + v[2] * c.position[2];
    };
    std::memset(f, 0, sizeof *f);
    for (int i = 0; i < 3; i++) {
        f->view_proj[0][i] = right[i] / tx;
        f->view_proj[1][i] = -up[i] / ty;
        f->view_proj[3][i] = forward[i];
        f->camera[i] = c.position[i];
        f->right[i] = right[i];
        f->up[i] = up[i];
        f->forward[i] = forward[i];
    }
    f->view_proj[0][3] = -dot(right) / tx;
    f->view_proj[1][3] = dot(up) / ty;
    f->view_proj[2][3] = near;
    f->view_proj[3][3] = -dot(forward);
    f->camera[3] = e->seconds;
    f->right[3] = tx;
    f->up[3] = ty;
    const float ce = std::cos(e->sun_elevation);
    f->sun[0] = ce * std::sin(e->sun_azimuth);
    f->sun[1] = std::sin(e->sun_elevation);
    f->sun[2] = -ce * std::cos(e->sun_azimuth);
    // Eyes adapt: a fixed curve from noon to twilight keeps runs repeatable.
    const float day = std::fmin(std::fmax((f->sun[1] + .12f) / .42f, 0.0f), 1.0f);
    f->forward[3] = 10.0f + 90.0f * std::pow(1 - day, 4.0f);
    f->sun[3] =
        c.position[1] - std::fmax(world_ground(e->world, c.position[0], c.position[2]), 0.0f);
    f->world[0] = world_size;
    f->world[1] = world_low;
    f->world[2] = world_range;
    f->world[3] = static_cast<float>(world_texels);
    f->screen[0] = static_cast<float>(e->width);
    f->screen[1] = static_cast<float>(e->height);
    f->screen[2] = static_cast<float>(e->frame % 4096);
    f->lighting[1] = e->color_index;
}

void stamp(Engine *e, VkCommandBuffer cmd, uint32_t slot, uint32_t index) {
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, e->queries,
                         slot * stamps + index);
}

void read_stamps(Engine *e, uint32_t slot) {
    uint64_t t[stamps] = {};
    const uint32_t used = 2 + e->plugin_count * 4;
    if (vkGetQueryPoolResults(e->device->device, e->queries, slot * stamps, used, sizeof t, t, 8,
                              VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return;
    e->gpu_frame_ms = static_cast<double>(t[1] - t[0]) * e->tick_ms;
    for (uint32_t i = 0; i < e->plugin_count; i++) {
        const uint64_t *p = t + 2 + i * 4;
        e->stats[i].gpu_ms = static_cast<double>((p[1] - p[0]) + (p[3] - p[2])) * e->tick_ms;
    }
}

void bind(Engine *e, VkCommandBuffer cmd) {
    for (const VkPipelineBindPoint point :
         {VK_PIPELINE_BIND_POINT_COMPUTE, VK_PIPELINE_BIND_POINT_GRAPHICS})
        vkCmdBindDescriptorSets(cmd, point, e->layout, 0, 1, &e->set, 0, nullptr);
}

void begin_scene(Engine *e, VkCommandBuffer cmd) {
    const VkPipelineStageFlags2 color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkPipelineStageFlags2 depth_stage =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    image_barrier(cmd, e->color_ms.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, color_stage,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    image_barrier(cmd, e->color.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | color_stage,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, color_stage,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    image_barrier(cmd, e->depth_ms.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depth_stage,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, depth_stage,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    VkRenderingAttachmentInfo color{};
    color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView = e->color_ms.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    color.resolveImageView = e->color.view;
    color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkRenderingAttachmentInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView = e->depth_ms.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkRenderingInfo r{};
    r.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    r.renderArea.extent = {e->width, e->height};
    r.layerCount = 1;
    r.colorAttachmentCount = 1;
    r.pColorAttachments = &color;
    r.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &r);
    const VkViewport v{0, 0, static_cast<float>(e->width), static_cast<float>(e->height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &v);
    vkCmdSetScissor(cmd, 0, 1, &r.renderArea);
}

VkShaderModule shader(Engine *e, const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    s.codeSize = bytes;
    s.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    vkCreateShaderModule(e->device->device, &s, nullptr, &m);
    return m;
}

} // namespace

bool plugins_schedule(const Plugin *const *plugins, uint32_t count, uint32_t *order) {
    uint32_t done = 0, placed = 0;
    while (placed < count) {
        uint32_t pick = count;
        for (uint32_t i = 0; i < count && pick == count; i++) {
            if (done & (1u << i))
                continue;
            bool ready = true;
            for (uint32_t j = 0; j < count; j++)
                if (j != i && !(done & (1u << j)) && (plugins[j]->writes & plugins[i]->reads))
                    ready = false;
            if (ready)
                pick = i;
        }
        if (pick == count)
            return false; // a cycle
        order[placed++] = pick;
        done |= 1u << pick;
    }
    return true;
}

bool engine_create(Engine *e, Device *d, const World *w, uint64_t vram_limit, uint32_t width,
                   uint32_t height, const Plugin *const *plugins, uint32_t count) {
    e->device = d;
    e->gpu.device = d;
    e->gpu.vram.limit = vram_limit;
    e->world = w;
    e->width = width;
    e->height = height;
    e->color_index = e->sampled_count++;
    e->output_index = e->storage_count++;
    if (count > max_plugins || !plugins_schedule(plugins, count, e->order)) {
        std::fprintf(stderr, "engine: plugins cannot be ordered\n");
        return false;
    }
    if (!make_layout(e) || !make_targets(e) || !make_frames(e)) {
        std::fprintf(stderr, "engine: cannot create GPU resources\n");
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint64_t before = e->gpu.vram.used.load();
        e->plugins[i] = plugins[i];
        e->plugin_count = i + 1;
        if (!plugins[i]->create(e, &e->states[i])) {
            std::fprintf(stderr, "engine: plugin %s failed to start\n", plugins[i]->name);
            return false;
        }
        e->stats[i].vram = e->gpu.vram.used.load() - before;
    }
    return true;
}

void engine_destroy(Engine *e) {
    if (!e->device)
        return;
    VkDevice d = e->device->device;
    vkDeviceWaitIdle(d);
    for (uint32_t i = e->plugin_count; i-- > 0;)
        if (e->states[i])
            e->plugins[i]->destroy(e, e->states[i]);
    for (uint32_t i = 0; i < frames_in_flight; i++) {
        vkDestroyFence(d, e->fences[i], nullptr);
        vkDestroyCommandPool(d, e->command_pools[i], nullptr);
        buffer_destroy(&e->gpu, &e->frame_data[i]);
    }
    drop_targets(e);
    vkDestroyQueryPool(d, e->queries, nullptr);
    vkDestroyPipelineLayout(d, e->layout, nullptr);
    vkDestroyDescriptorPool(d, e->pool, nullptr);
    vkDestroyDescriptorSetLayout(d, e->set_layout, nullptr);
    for (VkSampler s : e->samplers)
        vkDestroySampler(d, s, nullptr);
    if (e->gpu.live || e->gpu.vram.used.load())
        std::fprintf(stderr, "engine: leaked %u GPU resources\n", e->gpu.live);
}

bool engine_resize(Engine *e, uint32_t width, uint32_t height) {
    vkDeviceWaitIdle(e->device->device);
    drop_targets(e);
    e->width = width;
    e->height = height;
    if (!make_targets(e))
        return false;
    for (uint32_t i = 0; i < e->plugin_count; i++)
        if (e->plugins[i]->resize)
            e->plugins[i]->resize(e, e->states[i]);
    return true;
}

VkCommandBuffer engine_begin(Engine *e, const Camera &c) {
    VkDevice d = e->device->device;
    const uint32_t slot = static_cast<uint32_t>(e->frame % frames_in_flight);
    if (vkWaitForFences(d, 1, &e->fences[slot], VK_TRUE, gpu_timeout_ns) != VK_SUCCESS) {
        std::fprintf(stderr, "engine: the GPU did not finish in time\n");
        return VK_NULL_HANDLE;
    }
    if (e->slot_used[slot])
        read_stamps(e, slot);
    vkResetCommandPool(d, e->command_pools[slot], 0);
    VkCommandBuffer cmd = e->commands[slot];
    VkCommandBufferBeginInfo b{};
    b.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &b);
    vkCmdResetQueryPool(cmd, e->queries, slot * stamps, stamps);
    stamp(e, cmd, slot, 0);
    bind(e, cmd);

    auto *data = static_cast<FrameData *>(e->frame_data[slot].mapped);
    fill_frame(e, c, data);
    FrameContext f{cmd, slot, e->frame, data, e->frame_data[slot].address, &c};
    bool drawn = false;
    image_barrier(cmd, e->output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    auto scene = [&] {
        begin_scene(e, cmd);
        for (uint32_t k = 0; k < e->plugin_count; k++) {
            const uint32_t i = e->order[k];
            stamp(e, cmd, slot, 2 + i * 4 + 2);
            if (e->plugins[i]->draw) {
                const uint64_t t = os_now_ns();
                e->plugins[i]->draw(e, e->states[i], &f);
                e->stats[i].cpu_ms += static_cast<double>(os_now_ns() - t) / 1e6;
            }
            stamp(e, cmd, slot, 2 + i * 4 + 3);
        }
        vkCmdEndRendering(cmd);
        image_barrier(cmd, e->color.image, VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        drawn = true;
    };
    for (uint32_t k = 0; k < e->plugin_count; k++) {
        const uint32_t i = e->order[k];
        // The scene is drawn once, before the first plugin that reads it.
        if (!drawn && (e->plugins[i]->reads & res_scene))
            scene();
        stamp(e, cmd, slot, 2 + i * 4);
        const uint64_t t = os_now_ns();
        if (e->plugins[i]->update)
            e->plugins[i]->update(e, e->states[i], &f);
        const double spent = static_cast<double>(os_now_ns() - t) / 1e6;
        e->stats[i].cpu_ms = spent;
        stamp(e, cmd, slot, 2 + i * 4 + 1);
    }
    if (!drawn)
        scene();
    image_barrier(cmd, e->output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_READ_BIT);
    stamp(e, cmd, slot, 1);
    return cmd;
}

bool engine_submit(Engine *e, VkSemaphore wait, VkSemaphore signal) {
    const uint32_t slot = static_cast<uint32_t>(e->frame % frames_in_flight);
    VkCommandBuffer cmd = e->commands[slot];
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
        return false;
    vkResetFences(e->device->device, 1, &e->fences[slot]);
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    s.commandBufferCount = 1;
    s.pCommandBuffers = &cmd;
    if (wait) {
        s.waitSemaphoreCount = 1;
        s.pWaitSemaphores = &wait;
        s.pWaitDstStageMask = &stage;
    }
    if (signal) {
        s.signalSemaphoreCount = 1;
        s.pSignalSemaphores = &signal;
    }
    if (vkQueueSubmit(e->device->queue, 1, &s, e->fences[slot]) != VK_SUCCESS)
        return false;
    e->slot_used[slot] = true;
    e->frame++;
    return true;
}

VkCommandBuffer engine_once_begin(Engine *e) {
    vkDeviceWaitIdle(e->device->device);
    const uint32_t slot = static_cast<uint32_t>(e->frame % frames_in_flight);
    vkResetCommandPool(e->device->device, e->command_pools[slot], 0);
    VkCommandBufferBeginInfo b{};
    b.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(e->commands[slot], &b);
    bind(e, e->commands[slot]);
    return e->commands[slot];
}

bool engine_once_end(Engine *e) {
    const uint32_t slot = static_cast<uint32_t>(e->frame % frames_in_flight);
    VkSubmitInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    s.commandBufferCount = 1;
    s.pCommandBuffers = &e->commands[slot];
    return vkEndCommandBuffer(e->commands[slot]) == VK_SUCCESS &&
           vkQueueSubmit(e->device->queue, 1, &s, VK_NULL_HANDLE) == VK_SUCCESS &&
           vkDeviceWaitIdle(e->device->device) == VK_SUCCESS;
}

bool engine_capture(Engine *e, uint8_t *rgba) {
    const uint64_t bytes = uint64_t{e->width} * e->height * 4;
    Buffer b;
    if (!buffer_create(&e->gpu, &b, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, Place::readback))
        return false;
    VkCommandBuffer cmd = engine_once_begin(e);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = e->output.extent;
    vkCmdCopyImageToBuffer(cmd, e->output.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.buffer, 1,
                           &c);
    VkMemoryBarrier m{};
    m.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    m.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m,
                         0, nullptr, 0, nullptr);
    const bool ok = engine_once_end(e);
    // The reset command pool may have been the next frame's, whose stamps are still good.
    if (ok)
        std::memcpy(rgba, b.mapped, bytes);
    buffer_destroy(&e->gpu, &b);
    return ok;
}

uint32_t engine_sampled(Engine *e, VkImageView view) {
    write_descriptor(e, 0, e->sampled_count, view);
    return e->sampled_count++;
}

uint32_t engine_storage(Engine *e, VkImageView view) {
    write_descriptor(e, 1, e->storage_count, view);
    return e->storage_count++;
}

bool engine_compute(Engine *e, VkPipeline *p, const uint32_t *spirv, size_t bytes) {
    VkComputePipelineCreateInfo c{};
    c.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    c.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    c.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    c.stage.module = shader(e, spirv, bytes);
    c.stage.pName = "main";
    c.layout = e->layout;
    const bool ok = vkCreateComputePipelines(e->device->device, VK_NULL_HANDLE, 1, &c, nullptr,
                                             p) == VK_SUCCESS;
    vkDestroyShaderModule(e->device->device, c.stage.module, nullptr);
    return ok;
}

bool engine_draw(Engine *e, VkPipeline *p, const DrawPipeline &d) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = shader(e, d.vertex, d.vertex_bytes);
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = shader(e, d.fragment, d.fragment_bytes);
    stages[0].pName = stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = scene_samples;
    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = d.depth_write;
    ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;
    const VkDynamicState dynamic[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{};
    dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dynamic;
    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &color_format;
    rendering.depthAttachmentFormat = depth_format;
    VkGraphicsPipelineCreateInfo g{};
    g.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    g.pNext = &rendering;
    g.stageCount = 2;
    g.pStages = stages;
    g.pVertexInputState = &vi;
    g.pInputAssemblyState = &ia;
    g.pViewportState = &vp;
    g.pRasterizationState = &rs;
    g.pMultisampleState = &ms;
    g.pDepthStencilState = &ds;
    g.pColorBlendState = &cb;
    g.pDynamicState = &dy;
    g.layout = e->layout;
    const bool ok = vkCreateGraphicsPipelines(e->device->device, VK_NULL_HANDLE, 1, &g, nullptr,
                                              p) == VK_SUCCESS;
    for (const VkPipelineShaderStageCreateInfo &s : stages)
        vkDestroyShaderModule(e->device->device, s.module, nullptr);
    return ok;
}

void engine_push(Engine *e, VkCommandBuffer cmd, const void *data, uint32_t bytes) {
    vkCmdPushConstants(cmd, e->layout, VK_SHADER_STAGE_ALL, 0, bytes, data);
}

void engine_compute_barrier(VkCommandBuffer cmd) {
    VkMemoryBarrier2 m{};
    m.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    m.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    m.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    m.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                     VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    m.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo d{};
    d.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &m;
    vkCmdPipelineBarrier2(cmd, &d);
}

} // namespace lw
