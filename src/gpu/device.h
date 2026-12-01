#pragma once
#include <cstdint>
#include <vulkan/vulkan.h>

namespace lw {

// A headless Vulkan device with one queue that supports graphics and compute.
// Pass it by pointer and do not move it: validation reports into this struct.
struct Device {
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint64_t vram = 0; // the largest device-local heap
    uint32_t queue_family = 0;
    uint32_t validation_errors = 0;
    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = {};
};

// Validation is required when requested: a missing layer is a failure.
// Discrete GPUs are preferred, whatever order the driver lists them in, unless `name`
// is given: then the device name must contain it.
bool device_create(Device *d, bool validation, const char *name = nullptr);

// Prints the name of every usable device, one per line.
bool device_list();

// Returns false if validation reported any error during the device's life.
bool device_destroy(Device *d);

} // namespace lw
