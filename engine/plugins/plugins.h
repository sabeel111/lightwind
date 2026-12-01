#pragma once
#include "render/engine.h"

namespace lw {
extern const Plugin plugin_atmosphere, plugin_objects, plugin_terrain, plugin_tonemap;
constexpr uint32_t plugin_total = 4;
inline const Plugin *const all_plugins[plugin_total] = {&plugin_objects, &plugin_terrain,
                                                        &plugin_tonemap, &plugin_atmosphere};

// Mirrors Push in shaders/common.slang.
struct PushData {
    VkDeviceAddress frame;
    VkDeviceAddress data;
    VkDeviceAddress more;
    uint64_t unused;
    uint32_t a[4];
    uint32_t b[4];
};
} // namespace lw
