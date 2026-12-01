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
    float anisotropy = 1; // the most this device offers, up to 8
    uint64_t vram = 0;    // the largest device-local heap
    uint32_t queue_family = 0;
    uint32_t validation_errors = 0;
    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = {};
};

struct DeviceOptions {
    bool validation = false;    // required when requested: a missing layer is a failure
    const char *name = nullptr; // the device name must contain this
    const char *const *instance_extensions = nullptr;
    uint32_t instance_extension_count = 0;
    // Set to require a queue that can present. Also enables the swapchain extension.
    bool (*can_present)(VkInstance, VkPhysicalDevice, uint32_t family) = nullptr;
};

// Discrete GPUs are preferred, whatever order the driver lists them in.
bool device_create(Device *d, const DeviceOptions &o);

// Prints the name of every usable device, one per line.
bool device_list();

// Returns false if validation reported any error during the device's life.
bool device_destroy(Device *d);

} // namespace lw
