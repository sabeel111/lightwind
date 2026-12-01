#include "content/content.h"
#include "plugins/plugins.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#include "terrain_ps.h"
#include "terrain_shadow.h"
#include "terrain_vs.h"

namespace lw {
namespace {

constexpr uint32_t quads = 32, max_nodes = 4096, shadow_texels = 2048, shadow_slices = 16;
constexpr uint32_t bounds_levels = 9; // 256 cells of 64 m, down to one
constexpr float reach = 2.6f;         // a node splits nearer than this many times its size

struct Node {
    float x, z, size, range;
};

struct Terrain {
    float leaf, span, half, low_limit, high_limit; // metres, from the world
    Image height, water, normal, material, shadow, noise;
    uint32_t sampled[6], shadow_storage;
    VkPipeline compute = VK_NULL_HANDLE, pipeline = VK_NULL_HANDLE;
    Buffer indices, layers, nodes[frames_in_flight];
    uint32_t count = 0;
    bool shadow_ready = false;
    float low[bounds_levels][256 * 256], high[bounds_levels][256 * 256];
};

bool upload(Engine *e, Image *image, VkFormat format, const void *data, uint32_t texel_bytes,
            uint32_t texels = world_texels) {
    const uint64_t bytes = uint64_t{texels} * texels * texel_bytes;
    uint32_t mips = 1; // down to one texel
    while (texels >> mips)
        mips++;
    Buffer b;
    ImageInfo info{format,
                   texels,
                   texels,
                   1,
                   mips,
                   VK_SAMPLE_COUNT_1_BIT,
                   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    if (!image_create(&e->gpu, image, info) ||
        !buffer_create(&e->gpu, &b, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, Place::host))
        return false;
    std::memcpy(b.mapped, data, bytes);
    VkCommandBuffer cmd = engine_once_begin(e);
    auto barrier = [&](VkImageLayout from, VkAccessFlags2 src, VkAccessFlags2 dst) {
        image_barrier(cmd, image->image, VK_IMAGE_ASPECT_COLOR_BIT, from, VK_IMAGE_LAYOUT_GENERAL,
                      VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, src,
                      VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, dst);
    };
    barrier(VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = image->extent;
    vkCmdCopyBufferToImage(cmd, b.buffer, image->image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    for (uint32_t m = 1; m < mips; m++) {
        barrier(VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
        const auto from = static_cast<int32_t>(texels >> (m - 1)),
                   to = static_cast<int32_t>(texels >> m);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
        blit.srcOffsets[1] = {from, from, 1};
        blit.dstOffsets[1] = {to, to, 1};
        vkCmdBlitImage(cmd, image->image, VK_IMAGE_LAYOUT_GENERAL, image->image,
                       VK_IMAGE_LAYOUT_GENERAL, 1, &blit, VK_FILTER_LINEAR);
    }
    barrier(VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    const bool ok = engine_once_end(e);
    buffer_destroy(&e->gpu, &b);
    return ok;
}

// Tileable noise: two independent fractal sums, and the slope of the first. Sampling it
// costs far less than computing it per pixel, and mips keep it from shimmering.
constexpr uint32_t noise_texels = 512;

float lattice(int x, int y, int period, uint32_t seed) {
    const auto wrap = [period](int v) {
        return static_cast<uint32_t>(((v % period) + period) % period);
    };
    uint32_t h = wrap(x) * 0x8da6b343u ^ wrap(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return static_cast<float>((h ^ (h >> 15)) & 0xffff) / 65535;
}

float tile_noise(float u, float v, uint32_t seed) {
    float sum = 0, amp = .5f;
    int period = 8;
    for (uint32_t o = 0; o < 6; o++, period *= 2, amp *= .55f) {
        const float x = u * static_cast<float>(period), y = v * static_cast<float>(period);
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        float tx = x - static_cast<float>(ix), ty = y - static_cast<float>(iy);
        tx = tx * tx * (3 - 2 * tx);
        ty = ty * ty * (3 - 2 * ty);
        const float a = lattice(ix, iy, period, seed + o),
                    b = lattice(ix + 1, iy, period, seed + o);
        const float c = lattice(ix, iy + 1, period, seed + o),
                    d = lattice(ix + 1, iy + 1, period, seed + o);
        sum += amp * (a + (b - a) * tx + (c - a + (a - b - c + d) * tx) * ty);
    }
    return sum * .92f;
}

bool make_noise(Engine *e, Image *image) {
    auto *texels = new uint8_t[noise_texels * noise_texels * 4];
    constexpr float s = 1.0f / noise_texels;
    const auto pack = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255 + .5f);
    };
    for (uint32_t y = 0; y < noise_texels; y++)
        for (uint32_t x = 0; x < noise_texels; x++) {
            const float u = static_cast<float>(x) * s, v = static_cast<float>(y) * s,
                        h = tile_noise(u, v, 1);
            uint8_t *t = texels + (y * noise_texels + x) * 4;
            t[0] = pack(h);
            t[1] = pack(tile_noise(u, v, 77));
            t[2] = pack(.5f + (tile_noise(u + s, v, 1) - h) * 4);
            t[3] = pack(.5f + (tile_noise(u, v + s, 1) - h) * 4);
        }
    const bool ok = upload(e, image, VK_FORMAT_R8G8B8A8_UNORM, texels, 4, noise_texels);
    delete[] texels;
    return ok;
}

void make_bounds(Terrain *t, const World *w) {
    for (uint32_t y = 0; y < 256; y++)
        for (uint32_t x = 0; x < 256; x++) {
            uint16_t lo = 65535, hi = 0;
            for (uint32_t v = 0; v <= 16; v++)
                for (uint32_t u = 0; u <= 16; u++) {
                    const uint32_t i = std::min(y * 16 + v, world_texels - 1) * world_texels +
                                       std::min(x * 16 + u, world_texels - 1);
                    const uint16_t h = std::max(w->height[i], w->water[i]);
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                }
            t->low[0][y * 256 + x] = w->low + static_cast<float>(lo) / 65535 * w->range;
            t->high[0][y * 256 + x] = w->low + static_cast<float>(hi) / 65535 * w->range;
        }
    for (uint32_t l = 1; l < bounds_levels; l++) {
        const uint32_t n = 256u >> l;
        for (uint32_t y = 0; y < n; y++)
            for (uint32_t x = 0; x < n; x++) {
                float lo = 1e9f, hi = -1e9f;
                for (uint32_t k = 0; k < 4; k++) {
                    const uint32_t i = (y * 2 + k / 2) * n * 2 + x * 2 + k % 2;
                    lo = std::min(lo, t->low[l - 1][i]);
                    hi = std::max(hi, t->high[l - 1][i]);
                }
                t->low[l][y * n + x] = lo;
                t->high[l][y * n + x] = hi;
            }
    }
}

struct Select {
    const Terrain *t;
    const FrameData *f;
    Node *out;
    float origin[2]; // x and z of the camera's cell, from the centre
    uint32_t count;
    float plane[5][4]; // left, right, top, bottom, and behind the eye
};

bool visible(const Select *s, const float lo[3], const float hi[3]) {
    for (const float *p : s->plane) {
        float d = p[3];
        for (int k = 0; k < 3; k++)
            d += p[k] * (p[k] > 0 ? hi[k] : lo[k]);
        if (d < 0)
            return false;
    }
    return true;
}

void select(Select *s, float x, float z, float size) {
    float lo[3] = {x, -1, z}, hi[3] = {x + size, 1, z + size};
    const float half = s->t->half;
    if (x >= -half && z >= -half && x + size <= half && z + size <= half) {
        uint32_t l = 0;
        for (float c = half / 128; c < size && l + 1 < bounds_levels; c *= 2)
            l++;
        const auto ix = static_cast<uint32_t>((x + half) / size),
                   iz = static_cast<uint32_t>((z + half) / size);
        lo[1] = s->t->low[l][iz * (256u >> l) + ix];
        hi[1] = s->t->high[l][iz * (256u >> l) + ix];
    } else if (x < half && z < half && x + size > -half && z + size > -half) {
        lo[1] = s->t->low_limit;
        hi[1] = s->t->high_limit;
    }
    for (int k = 0; k < 3; k += 2) {
        lo[k] -= s->origin[k / 2];
        hi[k] -= s->origin[k / 2];
    }
    if (!visible(s, lo, hi))
        return;
    float d2 = 0;
    for (int k = 0; k < 3; k++) {
        const float c = s->f->camera[k], d = std::max({lo[k] - c, c - hi[k], 0.0f});
        d2 += d * d;
    }
    const float split = size * reach;
    if (size > s->t->leaf && d2 < split * split) {
        // Nearest first: what it hides is then not shaded.
        const int nearest = (s->f->camera[0] + s->origin[0] > x + size / 2 ? 1 : 0) |
                            (s->f->camera[2] + s->origin[1] > z + size / 2 ? 2 : 0);
        for (int i = 0; i < 4; i++) {
            const int k = i ^ nearest;
            select(s, x + (k & 1 ? size / 2 : 0), z + (k & 2 ? size / 2 : 0), size / 2);
        }
        return;
    }
    if (s->count < max_nodes)
        s->out[s->count++] = {lo[0], lo[2], size, size * 2 * reach};
}

bool create(Engine *e, void **state) {
    auto *t = new Terrain;
    *state = t;
    const World *w = &e->content->world;
    t->leaf = w->size / 128; // a vertex for every texel of the data
    t->span = w->size * 4;   // what lies at the edge continues past it
    t->half = w->size / 2;
    t->low_limit = w->low;
    t->high_limit = w->low + w->range;
    if (!upload(e, &t->height, VK_FORMAT_R16_UNORM, w->height, 2) ||
        !upload(e, &t->water, VK_FORMAT_R16_UNORM, w->water, 2) ||
        !upload(e, &t->normal, VK_FORMAT_R16G16_SNORM, w->normal, 4) ||
        !upload(e, &t->material, VK_FORMAT_R8G8B8A8_UNORM, w->material, 4) ||
        !make_noise(e, &t->noise))
        return false;
    ImageInfo shadow{VK_FORMAT_R16_SFLOAT,
                     shadow_texels,
                     shadow_texels,
                     1,
                     1,
                     VK_SAMPLE_COUNT_1_BIT,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
    constexpr uint32_t index_count = quads * quads * 6;
    if (!image_create(&e->gpu, &t->shadow, shadow) ||
        !buffer_create(&e->gpu, &t->indices, index_count * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                       Place::host))
        return false;
    if (!buffer_create(&e->gpu, &t->layers, sizeof(MaterialLayer) * max_layers,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host))
        return false;
    std::memcpy(t->layers.mapped, e->content->materials.layers, sizeof(MaterialLayer) * max_layers);
    for (Buffer &b : t->nodes)
        if (!buffer_create(&e->gpu, &b, max_nodes * sizeof(Node),
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, Place::host))
            return false;
    auto *index = static_cast<uint16_t *>(t->indices.mapped);
    for (uint32_t y = 0; y < quads; y++)
        for (uint32_t x = 0; x < quads; x++) {
            const auto i = static_cast<uint16_t>(y * (quads + 1) + x);
            for (const uint32_t k : {0u, quads + 1, 1u, 1u, quads + 1, quads + 2})
                *index++ = static_cast<uint16_t>(i + k);
        }
    make_bounds(t, w);
    const Image *images[6] = {&t->height,   &t->water,  &t->normal,
                              &t->material, &t->shadow, &t->noise};
    for (int i = 0; i < 6; i++)
        t->sampled[i] = engine_sampled(e, images[i]->view);
    t->shadow_storage = engine_storage(e, t->shadow.view);
    VkCommandBuffer cmd = engine_once_begin(e);
    image_barrier(cmd, t->shadow.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    return engine_once_end(e) &&
           engine_compute(e, &t->compute, terrain_shadow_spv, sizeof terrain_shadow_spv) &&
           engine_draw(e, &t->pipeline,
                       {terrain_vs_spv, terrain_ps_spv, sizeof terrain_vs_spv,
                        sizeof terrain_ps_spv, true});
}

void destroy(Engine *e, void *state) {
    auto *t = static_cast<Terrain *>(state);
    for (Image *i : {&t->height, &t->water, &t->normal, &t->material, &t->shadow, &t->noise})
        image_destroy(&e->gpu, i);
    buffer_destroy(&e->gpu, &t->indices);
    buffer_destroy(&e->gpu, &t->layers);
    for (Buffer &b : t->nodes)
        buffer_destroy(&e->gpu, &b);
    vkDestroyPipeline(e->device->device, t->compute, nullptr);
    vkDestroyPipeline(e->device->device, t->pipeline, nullptr);
    delete t;
}

void update(Engine *e, void *state, FrameContext *f) {
    auto *t = static_cast<Terrain *>(state);
    for (int i = 0; i < 4; i++)
        f->data->terrain[i] = t->sampled[i];
    f->data->lighting[0] = t->sampled[4];
    f->data->lighting[2] = t->sampled[5];

    const World &w = e->content->world;
    for (int k = 0; k < 2; k++)
        f->data->origin[k] =
            static_cast<float>(f->camera->position.cell[k * 2] - w.centre.cell[k * 2]) * cell_size;
    Select s{t,
             f->data,
             static_cast<Node *>(t->nodes[f->slot].mapped),
             {f->data->origin[0], f->data->origin[1]},
             0,
             {}};
    f->data->world[0] = w.size;
    f->data->world[1] = w.low;
    f->data->world[2] = w.range;
    f->data->world[3] = static_cast<float>(world_texels);
    f->data->screen[3] = w.sea ? 1 : 0;
    for (int p = 0; p < 5; p++)
        for (int k = 0; k < 4; k++)
            s.plane[p][k] = f->data->view_proj[3][k] +
                            (p == 4 ? 0 : (p & 1 ? -1.0f : 1.0f) * f->data->view_proj[p / 2][k]);
    select(&s, -t->span / 2, -t->span / 2, t->span);
    t->count = s.count;

    // The sun is slow: one slice a frame, but everything at once the first time.
    const uint32_t slices = t->shadow_ready ? 1 : shadow_slices;
    const uint32_t first = t->shadow_ready ? static_cast<uint32_t>(f->frame % shadow_slices) : 0;
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_COMPUTE, t->compute);
    constexpr uint32_t rows = shadow_texels / shadow_slices;
    for (uint32_t i = 0; i < slices; i++) {
        const PushData push{
            f->data_address, 0, 0, 0, {t->shadow_storage, (first + i) * rows, 0, 0}, {}};
        engine_push(e, f->cmd, &push, sizeof push);
        vkCmdDispatch(f->cmd, shadow_texels / 8, rows / 8, 1);
    }
    engine_compute_barrier(f->cmd);
    t->shadow_ready = true;
}

void draw(Engine *e, void *state, FrameContext *f) {
    auto *t = static_cast<Terrain *>(state);
    const PushData push{f->data_address,
                        t->nodes[f->slot].address,
                        t->layers.address,
                        0,
                        {e->content->materials.count, 0, 0, 0},
                        {}};
    engine_push(e, f->cmd, &push, sizeof push);
    vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, t->pipeline);
    vkCmdBindIndexBuffer(f->cmd, t->indices.buffer, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(f->cmd, quads * quads * 6, t->count, 0, 0, 0);
}

} // namespace

const Plugin plugin_terrain{"terrain",
                            res_atmosphere,
                            res_terrain | res_shadow | res_scene,
                            10.0f,
                            uint64_t{400} << 20,
                            create,
                            destroy,
                            update,
                            draw,
                            nullptr};

} // namespace lw
