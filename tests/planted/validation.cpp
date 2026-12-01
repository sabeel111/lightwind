// Planted bug: Vulkan forbids zero-sized buffers.
#include "gpu/device.h"
int main() {
    lw::Device d;
    if (!lw::device_create(&d, {.validation = true}))
        return 2;
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VkBuffer buffer = VK_NULL_HANDLE;
    vkCreateBuffer(d.device, &info, nullptr, &buffer);
    vkDestroyBuffer(d.device, buffer, nullptr);
    return lw::device_destroy(&d) ? 0 : 1;
}
