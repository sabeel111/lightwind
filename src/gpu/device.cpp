#include "gpu/device.h"
#include <cstdio>
#include <cstring>

namespace lw {
namespace {

constexpr uint32_t max_devices = 16;
constexpr uint32_t max_families = 32;
constexpr const char *validation_layer = "VK_LAYER_KHRONOS_validation";

VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                          VkDebugUtilsMessageTypeFlagsEXT,
                                          const VkDebugUtilsMessengerCallbackDataEXT *data,
                                          void *user) {
    std::fprintf(stderr, "vulkan: %s\n", data->pMessage);
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        static_cast<Device *>(user)->validation_errors++;
    return VK_FALSE;
}

bool find_queue(VkPhysicalDevice physical, uint32_t *family) {
    VkQueueFamilyProperties families[max_families];
    uint32_t count = max_families;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
    constexpr VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    for (uint32_t i = 0; i < count; i++) {
        if ((families[i].queueFlags & need) == need) {
            *family = i;
            return true;
        }
    }
    return false;
}

int rank(VkPhysicalDeviceType type) {
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 3;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 2;
    default:
        return 1;
    }
}

bool has_validation_layer() {
    VkLayerProperties layers[64];
    uint32_t count = 64;
    vkEnumerateInstanceLayerProperties(&count, layers);
    for (uint32_t i = 0; i < count; i++)
        if (std::strcmp(layers[i].layerName, validation_layer) == 0)
            return true;
    return false;
}

bool create(Device *d, bool validation) {
    if (validation && !has_validation_layer()) {
        std::fprintf(stderr, "gpu: validation requested but %s is missing\n", validation_layer);
        return false;
    }

    VkDebugUtilsMessengerCreateInfoEXT debug{};
    debug.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
    debug.pfnUserCallback = on_message;
    debug.pUserData = d;

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "lightwind";
    app.apiVersion = VK_API_VERSION_1_3;

    const char *extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    if (validation) {
        ici.pNext = &debug; // also covers instance creation and destruction
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = &validation_layer;
        ici.enabledExtensionCount = 1;
        ici.ppEnabledExtensionNames = &extension;
    }
    if (vkCreateInstance(&ici, nullptr, &d->instance) != VK_SUCCESS) {
        std::fprintf(stderr, "gpu: cannot create a Vulkan instance\n");
        return false;
    }
    if (validation) {
        auto make = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(d->instance, "vkCreateDebugUtilsMessengerEXT"));
        if (!make || make(d->instance, &debug, nullptr, &d->messenger) != VK_SUCCESS)
            return false;
    }

    VkPhysicalDevice devices[max_devices];
    uint32_t count = max_devices;
    vkEnumeratePhysicalDevices(d->instance, &count, devices);
    int best = 0;
    for (uint32_t i = 0; i < count; i++) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devices[i], &props);
        uint32_t family = 0;
        if (props.apiVersion < VK_API_VERSION_1_3 || !find_queue(devices[i], &family))
            continue;
        if (rank(props.deviceType) > best) {
            best = rank(props.deviceType);
            d->physical = devices[i];
            d->queue_family = family;
            std::memcpy(d->name, props.deviceName, sizeof d->name);
        }
    }
    if (!best) {
        std::fprintf(stderr, "gpu: no Vulkan 1.3 device found\n");
        return false;
    }

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = d->queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    VkPhysicalDeviceVulkan12Features features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features.bufferDeviceAddress = VK_TRUE;

    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = &features;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    VkPhysicalDeviceFeatures base{};
    base.shaderInt64 = VK_TRUE; // buffer addresses in shaders
    dci.pEnabledFeatures = &base;
    if (vkCreateDevice(d->physical, &dci, nullptr, &d->device) != VK_SUCCESS) {
        std::fprintf(stderr, "gpu: cannot create a device on %s\n", d->name);
        return false;
    }
    vkGetDeviceQueue(d->device, d->queue_family, 0, &d->queue);
    return true;
}

} // namespace

bool device_create(Device *d, bool validation) {
    *d = {};
    if (create(d, validation))
        return true;
    device_destroy(d);
    return false;
}

bool device_destroy(Device *d) {
    if (d->device)
        vkDestroyDevice(d->device, nullptr);
    if (d->messenger) {
        auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(d->instance, "vkDestroyDebugUtilsMessengerEXT"));
        destroy(d->instance, d->messenger, nullptr);
    }
    if (d->instance)
        vkDestroyInstance(d->instance, nullptr);
    const bool clean = d->validation_errors == 0;
    *d = {};
    return clean;
}

} // namespace lw
