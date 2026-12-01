#include "gpu/memory.h"
#include <cstdio>

namespace lw {
namespace {

bool charge(Gpu *g, uint64_t bytes) {
    const uint64_t used = g->vram.used.load();
    if (used > g->vram.limit || bytes > g->vram.limit - used) {
        std::fprintf(stderr, "gpu: over the VRAM cap: %llu + %llu > %llu bytes\n",
                     static_cast<unsigned long long>(used), static_cast<unsigned long long>(bytes),
                     static_cast<unsigned long long>(g->vram.limit));
        return false;
    }
    g->vram.used.fetch_add(bytes);
    return true;
}

// One allocation per resource: there are dozens, and drivers allow thousands.
bool allocate(Gpu *g, const VkMemoryRequirements &need, Place place, VkDeviceMemory *memory,
              uint64_t *charged) {
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(g->device->physical, &props);
    constexpr VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const VkMemoryPropertyFlags wanted[2] = {
        place == Place::device ? VkMemoryPropertyFlags{VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT}
        : place == Place::host ? host
                               : host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
        place == Place::device ? VkMemoryPropertyFlags{0} : host};
    for (const VkMemoryPropertyFlags want : wanted) {
        for (uint32_t i = 0; i < props.memoryTypeCount; i++) {
            const VkMemoryType &type = props.memoryTypes[i];
            if (!(need.memoryTypeBits & (1u << i)) || (type.propertyFlags & want) != want)
                continue;
            const bool local =
                props.memoryHeaps[type.heapIndex].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
            const uint64_t bytes = local ? need.size : 0;
            if (!charge(g, bytes))
                return false;
            VkMemoryAllocateFlagsInfo flags{};
            flags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
            flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
            VkMemoryAllocateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            info.pNext = &flags;
            info.allocationSize = need.size;
            info.memoryTypeIndex = i;
            if (vkAllocateMemory(g->device->device, &info, nullptr, memory) != VK_SUCCESS) {
                g->vram.used.fetch_sub(bytes);
                return false;
            }
            *charged = bytes;
            return true;
        }
    }
    return false;
}

} // namespace

bool buffer_create(Gpu *g, Buffer *b, uint64_t bytes, VkBufferUsageFlags usage, Place place) {
    *b = {};
    VkDevice d = g->device->device;
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    if (vkCreateBuffer(d, &info, nullptr, &b->buffer) != VK_SUCCESS)
        return false;
    g->live++;
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(d, b->buffer, &need);
    if (!allocate(g, need, place, &b->memory, &b->charged) ||
        vkBindBufferMemory(d, b->buffer, b->memory, 0) != VK_SUCCESS ||
        (place != Place::device &&
         vkMapMemory(d, b->memory, 0, VK_WHOLE_SIZE, 0, &b->mapped) != VK_SUCCESS)) {
        buffer_destroy(g, b);
        return false;
    }
    VkBufferDeviceAddressInfo a{};
    a.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    a.buffer = b->buffer;
    b->address = vkGetBufferDeviceAddress(d, &a);
    return true;
}

void buffer_destroy(Gpu *g, Buffer *b) {
    if (!b->buffer)
        return;
    vkDestroyBuffer(g->device->device, b->buffer, nullptr);
    vkFreeMemory(g->device->device, b->memory, nullptr);
    g->vram.used.fetch_sub(b->charged);
    g->live--;
    *b = {};
}

bool image_create(Gpu *g, Image *i, const ImageInfo &info) {
    *i = {};
    VkDevice d = g->device->device;
    VkImageCreateInfo c{};
    c.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    c.imageType = info.depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    c.format = info.format;
    c.extent = {info.width, info.height, info.depth};
    c.mipLevels = info.mips;
    c.arrayLayers = 1;
    c.samples = info.samples;
    c.usage = info.usage;
    if (vkCreateImage(d, &c, nullptr, &i->image) != VK_SUCCESS)
        return false;
    g->live++;
    i->format = info.format;
    i->extent = c.extent;
    i->mips = info.mips;
    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(d, i->image, &need);
    VkImageViewCreateInfo v{};
    v.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    v.image = i->image;
    v.viewType = info.depth > 1 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
    v.format = info.format;
    v.subresourceRange = {info.aspect, 0, info.mips, 0, 1};
    if (!allocate(g, need, Place::device, &i->memory, &i->charged) ||
        vkBindImageMemory(d, i->image, i->memory, 0) != VK_SUCCESS ||
        vkCreateImageView(d, &v, nullptr, &i->view) != VK_SUCCESS) {
        image_destroy(g, i);
        return false;
    }
    return true;
}

void image_destroy(Gpu *g, Image *i) {
    if (!i->image)
        return;
    vkDestroyImageView(g->device->device, i->view, nullptr);
    vkDestroyImage(g->device->device, i->image, nullptr);
    vkFreeMemory(g->device->device, i->memory, nullptr);
    g->vram.used.fetch_sub(i->charged);
    g->live--;
    *i = {};
}

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                   VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 src_stage,
                   VkAccessFlags2 src, VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
    VkDependencyInfo d{};
    d.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    d.imageMemoryBarrierCount = 1;
    d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

} // namespace lw
