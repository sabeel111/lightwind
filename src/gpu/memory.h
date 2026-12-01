#pragma once
#include "core/memory.h"
#include "gpu/device.h"

namespace lw {

// Every GPU allocation is charged here before it is made, and refused over the cap.
struct Gpu {
    Device *device = nullptr;
    Budget vram;
    uint32_t live = 0; // buffers and images not yet destroyed
};

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceAddress address = 0;
    void *mapped = nullptr; // only for host buffers
    uint64_t charged = 0;
};

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent3D extent = {};
    uint32_t mips = 1;
    uint64_t charged = 0;
};

// Host buffers are mapped and coherent. Readback buffers are also cached when possible.
enum class Place { device, host, readback };

bool buffer_create(Gpu *g, Buffer *b, uint64_t bytes, VkBufferUsageFlags usage, Place place);
void buffer_destroy(Gpu *g, Buffer *b);

struct ImageInfo {
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 1, height = 1, depth = 1, mips = 1;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageUsageFlags usage = 0;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
};

bool image_create(Gpu *g, Image *i, const ImageInfo &info);
void image_destroy(Gpu *g, Image *i);

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                   VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 src_stage,
                   VkAccessFlags2 src, VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst);

} // namespace lw
