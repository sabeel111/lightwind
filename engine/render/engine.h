#pragma once
#include "content/scene.h"
#include "core/jobs.h"
#include "core/safety.h"
#include "gpu/memory.h"

namespace lw {

struct Content;

constexpr uint32_t frames_in_flight = 2;
constexpr uint32_t max_plugins = 16;
constexpr VkFormat color_format = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat depth_format = VK_FORMAT_D32_SFLOAT;
constexpr VkFormat output_format = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkSampleCountFlagBits scene_samples = VK_SAMPLE_COUNT_4_BIT; // always supported

// Mirrors Frame in shaders/common.slang. Only vec4s, so every layout rule agrees.
struct FrameData {
    float view_proj[4][4];  // rows
    float origin[4];        // the camera's cell, from the centre of the world: x, z
    float camera[4];        // position from the corner of that cell, seconds
    float right[4];         // axis, tangent of half the horizontal field of view
    float up[4];            // axis, tangent of half the vertical field of view
    float forward[4];       // axis, exposure
    float sun[4];           // direction to the sun, 0
    float world[4];         // size, low, range, texels
    float screen[4];        // width, height, frame, 1 if there is a sea
    uint32_t atmosphere[4]; // transmittance, multiple scattering, sky view, aerial
    uint32_t terrain[4];    // height, water, normal, material
    uint32_t lighting[4];   // sun shadow, scene color, 0, 0
};

struct Engine;

struct FrameContext {
    VkCommandBuffer cmd;
    uint32_t slot; // which frame in flight
    uint64_t frame;
    FrameData *data; // the shaders see this after every update has run
    VkDeviceAddress data_address;
    const Camera *camera;
};

// Shared data that plugins declare they read and write. The order comes from this.
enum : uint32_t {
    res_atmosphere = 1u << 0,
    res_terrain = 1u << 1,
    res_shadow = 1u << 2,
    res_scene = 1u << 3,
    res_output = 1u << 4,
};

struct Plugin {
    const char *name;
    uint32_t reads, writes;
    float gpu_budget_ms; // at 1920x1080 on the floor hardware
    uint64_t vram_budget;
    bool (*create)(Engine *e, void **state);
    void (*destroy)(Engine *e, void *state);
    void (*update)(Engine *e, void *state, FrameContext *f); // outside the scene pass
    void (*draw)(Engine *e, void *state, FrameContext *f);   // inside it
    void (*resize)(Engine *e, void *state);                  // after the targets change
};

// Sorts so that whatever writes a resource runs before what reads it.
bool plugins_schedule(const Plugin *const *plugins, uint32_t count, uint32_t *order);

struct PluginStats {
    double gpu_ms = 0, cpu_ms = 0; // the latest finished frame
    uint64_t vram = 0;
};

struct Engine {
    Device *device = nullptr;
    Gpu gpu;
    const Content *content = nullptr; // for plugins
    Jobs *jobs = nullptr;             // for plugins; may be null
    uint32_t width = 0, height = 0;

    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkSampler samplers[2] = {}; // clamp, repeat
    VkPipelineLayout layout = VK_NULL_HANDLE;
    uint32_t sampled_count = 0, storage_count = 0;

    Image color_ms, depth_ms, color, output;
    uint32_t color_index = 0, output_index = 0;
    Buffer frame_data[frames_in_flight];
    VkCommandPool command_pools[frames_in_flight] = {};
    VkCommandBuffer commands[frames_in_flight] = {};
    VkFence fences[frames_in_flight] = {};
    VkQueryPool queries = VK_NULL_HANDLE;
    bool slot_used[frames_in_flight] = {};
    double tick_ms = 0;

    const Plugin *plugins[max_plugins] = {};
    void *states[max_plugins] = {};
    PluginStats stats[max_plugins];
    uint32_t order[max_plugins] = {};
    uint32_t plugin_count = 0;
    double gpu_frame_ms = 0;
    uint64_t frame = 0;
    float sun_elevation = 0.5f, sun_azimuth = 1.0f; // radians
    float seconds = 0;
    bool wait_for_loading = false; // never show a world that is still loading
    float between = 1;             // how far between the last two ticks to draw moving things
    const LwPart *parts = nullptr; // what the game draws itself with
    uint32_t part_count = 0;
    uint64_t highlight = 0; // an object to light up
};

bool engine_create(Engine *e, Device *d, const Content *c, uint64_t vram_limit, uint32_t width,
                   uint32_t height, const Plugin *const *plugins, uint32_t count);
void engine_destroy(Engine *e);
bool engine_resize(Engine *e, uint32_t width, uint32_t height);

// Records one frame into the output image, which ends in TRANSFER_SRC layout. The caller
// may add commands before engine_submit. Null means the GPU was lost or timed out.
VkCommandBuffer engine_begin(Engine *e, const Camera &c);
bool engine_submit(Engine *e, VkSemaphore wait, VkSemaphore signal);

// Copies the output of the frame just submitted into `rgba`. Waits for the GPU.
bool engine_capture(Engine *e, uint8_t *rgba);

// For plugins.
uint32_t engine_sampled(Engine *e, VkImageView view);
uint32_t engine_storage(Engine *e, VkImageView view);
bool engine_compute(Engine *e, VkPipeline *p, const uint32_t *spirv, size_t bytes);
struct DrawPipeline {
    const uint32_t *vertex, *fragment;
    size_t vertex_bytes, fragment_bytes;
    bool depth_write;
};
bool engine_draw(Engine *e, VkPipeline *p, const DrawPipeline &d);
void engine_push(Engine *e, VkCommandBuffer cmd, const void *data, uint32_t bytes);
void engine_compute_barrier(VkCommandBuffer cmd);

// One-off work outside frames, such as uploads.
VkCommandBuffer engine_once_begin(Engine *e);
bool engine_once_end(Engine *e);

} // namespace lw
