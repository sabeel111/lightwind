// lightwind-view: the same engine in a window. Only this file knows about SDL.
#include "engine/scene.h"
#include "plugins/plugins.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr uint32_t max_images = 8;

struct Swapchain {
    VkSwapchainKHR chain = VK_NULL_HANDLE;
    VkImage images[max_images] = {};
    VkSemaphore rendered[max_images] = {}; // one per image: presenting holds on to it
    VkSemaphore acquired[lw::frames_in_flight] = {};
    uint32_t count = 0, width = 0, height = 0;
};

bool swapchain_create(Swapchain *s, const lw::Device &d, VkSurfaceKHR surface, SDL_Window *window) {
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(d.physical, surface, &caps) != VK_SUCCESS)
        return false;
    VkSurfaceFormatKHR formats[64];
    uint32_t format_count = 64;
    vkGetPhysicalDeviceSurfaceFormatsKHR(d.physical, surface, &format_count, formats);
    VkSurfaceFormatKHR format = formats[0];
    for (uint32_t i = 0; i < format_count; i++)
        if (formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
            (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM ||
             formats[i].format == VK_FORMAT_R8G8B8A8_UNORM)) {
            format = formats[i];
            break;
        }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)
        extent = {std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width,
                             caps.maxImageExtent.width),
                  std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height,
                             caps.maxImageExtent.height)};
    if (!extent.width || !extent.height)
        return false;
    VkSwapchainCreateInfoKHR c{};
    c.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    c.surface = surface;
    c.minImageCount = std::max(caps.minImageCount, 3u);
    if (caps.maxImageCount)
        c.minImageCount = std::min(c.minImageCount, caps.maxImageCount);
    c.imageFormat = format.format;
    c.imageColorSpace = format.colorSpace;
    c.imageExtent = extent;
    c.imageArrayLayers = 1;
    c.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    c.preTransform = caps.currentTransform;
    c.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & c.compositeAlpha))
        c.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    c.presentMode = VK_PRESENT_MODE_FIFO_KHR; // the display's own rate, whatever it is
    c.clipped = VK_TRUE;
    c.oldSwapchain = s->chain;
    VkSwapchainKHR chain = VK_NULL_HANDLE;
    if (vkCreateSwapchainKHR(d.device, &c, nullptr, &chain) != VK_SUCCESS)
        return false;
    vkDestroySwapchainKHR(d.device, s->chain, nullptr);
    s->chain = chain;
    s->count = max_images;
    if (vkGetSwapchainImagesKHR(d.device, chain, &s->count, s->images) != VK_SUCCESS)
        return false;
    s->width = extent.width;
    s->height = extent.height;
    VkSemaphoreCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    bool ok = true;
    for (VkSemaphore *list : {s->rendered, s->acquired})
        for (uint32_t i = 0; i < (list == s->rendered ? max_images : lw::frames_in_flight); i++) {
            vkDestroySemaphore(d.device, list[i], nullptr);
            ok = vkCreateSemaphore(d.device, &info, nullptr, &list[i]) == VK_SUCCESS && ok;
        }
    return ok;
}

void swapchain_destroy(Swapchain *s, const lw::Device &d) {
    for (VkSemaphore x : s->rendered)
        vkDestroySemaphore(d.device, x, nullptr);
    for (VkSemaphore x : s->acquired)
        vkDestroySemaphore(d.device, x, nullptr);
    vkDestroySwapchainKHR(d.device, s->chain, nullptr);
}

struct Player {
    lw::Camera camera;
    float velocity[3] = {};
    float speed = 40;
    bool walking = false;
    float time_rate = 0; // degrees of sun per second
    float elevation = 28, azimuth = 235;
};

float surface(const lw::World *w, float x, float z) {
    return std::max(lw::world_ground(w, x, z), lw::world_water(w, x, z));
}

void move(Player *p, const lw::World *w, float dt) {
    int n = 0;
    const bool *k = SDL_GetKeyboardState(&n);
    const float f = static_cast<float>(k[SDL_SCANCODE_W]) - static_cast<float>(k[SDL_SCANCODE_S]);
    const float r = static_cast<float>(k[SDL_SCANCODE_D]) - static_cast<float>(k[SDL_SCANCODE_A]);
    const float u =
        static_cast<float>(k[SDL_SCANCODE_SPACE]) - static_cast<float>(k[SDL_SCANCODE_LCTRL]);
    const float cy = std::cos(p->camera.yaw), sy = std::sin(p->camera.yaw);
    const float cp = p->walking ? 1 : std::cos(p->camera.pitch),
                sp = p->walking ? 0 : std::sin(p->camera.pitch);
    float speed = p->walking ? 4.5f : p->speed;
    if (k[SDL_SCANCODE_LSHIFT])
        speed *= p->walking ? 2.2f : 6.0f;
    const float want[3] = {(sy * cp * f + cy * r) * speed, (sp * f + (p->walking ? 0 : u)) * speed,
                           (-cy * cp * f + sy * r) * speed};
    const float ease = 1 - std::exp(-dt * 9);
    float *at = p->camera.position;
    for (int i = 0; i < 3; i++) {
        p->velocity[i] += (want[i] - p->velocity[i]) * ease;
        at[i] += p->velocity[i] * dt;
    }
    const float floor = surface(w, at[0], at[2]) + 1.75f;
    if (p->walking)
        at[1] += (floor - at[1]) * (1 - std::exp(-dt * 14));
    at[1] = std::clamp(at[1], floor - (p->walking ? .6f : 0.0f), 20000.0f);
    const float turn = static_cast<float>(k[SDL_SCANCODE_RIGHTBRACKET]) -
                       static_cast<float>(k[SDL_SCANCODE_LEFTBRACKET]);
    p->elevation += (p->time_rate + turn * 12) * dt;
    if (p->elevation > 190)
        p->elevation = -10;
    if (p->elevation < -10)
        p->elevation = 190;
}

bool show(Swapchain *s, lw::Engine *e, const lw::Camera &camera, bool *stale) {
    VkDevice d = e->device->device;
    VkSemaphore acquired = s->acquired[e->frame % lw::frames_in_flight];
    // The semaphore may still be in use until this slot's frame has finished.
    vkWaitForFences(d, 1, &e->fences[e->frame % lw::frames_in_flight], VK_TRUE, 5'000'000'000u);
    uint32_t i = 0;
    const VkResult got =
        vkAcquireNextImageKHR(d, s->chain, 1'000'000'000u, acquired, VK_NULL_HANDLE, &i);
    if (got == VK_TIMEOUT || got == VK_NOT_READY)
        return true; // hidden: try again later
    if (got == VK_ERROR_OUT_OF_DATE_KHR) {
        *stale = true;
        return true;
    }
    if (got != VK_SUCCESS && got != VK_SUBOPTIMAL_KHR)
        return false;
    VkCommandBuffer cmd = lw::engine_begin(e, camera);
    if (!cmd)
        return false;
    const VkImageAspectFlags color = VK_IMAGE_ASPECT_COLOR_BIT;
    lw::image_barrier(cmd, s->images[i], color, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageBlit b{};
    b.srcSubresource = b.dstSubresource = {color, 0, 0, 1};
    b.srcOffsets[1] = {static_cast<int32_t>(e->width), static_cast<int32_t>(e->height), 1};
    b.dstOffsets[1] = {static_cast<int32_t>(s->width), static_cast<int32_t>(s->height), 1};
    vkCmdBlitImage(cmd, e->output.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->images[i],
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
    lw::image_barrier(cmd, s->images[i], color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0);
    if (!lw::engine_submit(e, acquired, s->rendered[i]))
        return false;
    VkPresentInfoKHR p{};
    p.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    p.waitSemaphoreCount = 1;
    p.pWaitSemaphores = &s->rendered[i];
    p.swapchainCount = 1;
    p.pSwapchains = &s->chain;
    p.pImageIndices = &i;
    const VkResult shown = vkQueuePresentKHR(e->device->queue, &p);
    *stale = *stale || shown == VK_ERROR_OUT_OF_DATE_KHR || shown == VK_SUBOPTIMAL_KHR;
    return shown == VK_SUCCESS || *stale;
}

int loop(SDL_Window *window, VkSurfaceKHR surface, lw::Device *d, lw::Engine *e, Swapchain *s,
         Player *p, const lw::World *w, lw::Watchdog *dog, uint32_t quit_after) {
    uint64_t before = lw::os_now_ns(), titled = before;
    uint32_t shown = 0, frames = 0;
    bool stale = false, full = false;
    while (lw::watchdog_stop(dog) == lw::Stop::none) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT)
                return 0;
            if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
                stale = true;
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                SDL_SetWindowRelativeMouseMode(window, true);
            if (ev.type == SDL_EVENT_MOUSE_WHEEL)
                p->speed = std::clamp(p->speed * std::pow(1.2f, ev.wheel.y), 2.0f, 800.0f);
            if (ev.type == SDL_EVENT_MOUSE_MOTION && SDL_GetWindowRelativeMouseMode(window)) {
                p->camera.yaw += ev.motion.xrel * .0022f;
                p->camera.pitch =
                    std::clamp(p->camera.pitch - ev.motion.yrel * .0022f, -1.55f, 1.55f);
            }
            if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat)
                continue;
            switch (ev.key.scancode) {
            case SDL_SCANCODE_ESCAPE:
                if (!SDL_GetWindowRelativeMouseMode(window))
                    return 0;
                SDL_SetWindowRelativeMouseMode(window, false);
                break;
            case SDL_SCANCODE_G:
                p->walking = !p->walking;
                break;
            case SDL_SCANCODE_T:
                p->time_rate = p->time_rate > 0 ? 0 : 1.5f;
                break;
            case SDL_SCANCODE_F11:
                full = !full;
                SDL_SetWindowFullscreen(window, full);
                break;
            default:
                break;
            }
        }
        const uint64_t now = lw::os_now_ns();
        const float dt = std::min(static_cast<float>(now - before) * 1e-9f, .1f);
        before = now;
        if (stale) {
            vkDeviceWaitIdle(d->device);
            if (!swapchain_create(s, *d, surface, window)) {
                SDL_Delay(50); // minimized, perhaps
                continue;
            }
            if ((s->width != e->width || s->height != e->height) &&
                !lw::engine_resize(e, s->width, s->height))
                return 1;
            stale = false;
        }
        move(p, w, dt);
        e->seconds += dt;
        e->sun_elevation = p->elevation * 0.01745329252f;
        e->sun_azimuth = p->azimuth * 0.01745329252f;
        if (!show(s, e, p->camera, &stale))
            return 1;
        shown++;
        if (quit_after && ++frames >= quit_after)
            return 0;
        if (now - titled > 500'000'000u) {
            char title[256];
            std::snprintf(title, sizeof title, "Lightwind | %.0f fps | GPU %.1f ms | %s | %s",
                          static_cast<double>(shown) * 1e9 / static_cast<double>(now - titled),
                          e->gpu_frame_ms, p->walking ? "walking" : "flying", d->name);
            SDL_SetWindowTitle(window, title);
            titled = now;
            shown = 0;
        }
    }
    std::fprintf(stderr, "view: stopped for safety: %s\n", lw::stop_name(lw::watchdog_stop(dog)));
    return 3;
}

} // namespace

int main(int argc, char **argv) {
    const char *gpu = nullptr, *cache = "build";
    uint32_t seed = 1, quit_after = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--gpu"))
            gpu = argv[i + 1];
        if (!std::strcmp(argv[i], "--cache"))
            cache = argv[i + 1];
        if (!std::strcmp(argv[i], "--seed"))
            seed = static_cast<uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
        if (!std::strcmp(argv[i], "--frames"))
            quit_after = static_cast<uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "view: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window =
        SDL_CreateWindow("Lightwind", 1600, 900, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    uint32_t count = 0;
    const char *const *extensions = window ? SDL_Vulkan_GetInstanceExtensions(&count) : nullptr;
    lw::Device d;
    lw::DeviceOptions o;
    o.name = gpu;
    o.instance_extensions = extensions;
    o.instance_extension_count = count;
    o.can_present = SDL_Vulkan_GetPresentationSupport;
    if (!extensions || !lw::device_create(&d, o)) {
        std::fprintf(stderr, "view: cannot open a Vulkan window %s\n", SDL_GetError());
        return 1;
    }
    lw::Limits l = lw::limits_for(lw::os_ram_available(), d.vram);
    l.timeout_s = 0; // a person decides when to leave
    lw::Budget ram;
    ram.limit = l.ram;
    lw::Watchdog *dog = lw::watchdog_start(l);
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    Swapchain s;
    lw::Arena a;
    lw::World w;
    lw::Engine e;
    int code = 1;
    if (lw::arena_create(&a, &ram, "view", size_t{4} << 30) &&
        lw::world_open(&w, &a, seed, cache) &&
        SDL_Vulkan_CreateSurface(window, d.instance, nullptr, &surface) &&
        swapchain_create(&s, d, surface, window) &&
        lw::engine_create(&e, &d, &w, l.vram, s.width, s.height, lw::all_plugins,
                          lw::plugin_total)) {
        Player p;
        std::copy(w.spawn, w.spawn + 3, p.camera.position);
        p.camera.yaw = w.spawn_yaw;
        std::printf(
            "click to look around | WASD move | Space, Ctrl up, down | Shift faster | wheel speed\n"
            "G walk or fly | [ ] move the sun | T let time pass | F11 fullscreen | Esc release, "
            "quit\n");
        code = loop(window, surface, &d, &e, &s, &p, &w, dog, quit_after);
    }
    if (d.device)
        vkDeviceWaitIdle(d.device);
    lw::engine_destroy(&e);
    swapchain_destroy(&s, d);
    SDL_Vulkan_DestroySurface(d.instance, surface, nullptr);
    lw::arena_destroy(&a);
    lw::watchdog_end(dog);
    const bool clean = lw::device_destroy(&d);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return clean ? code : 1;
}
