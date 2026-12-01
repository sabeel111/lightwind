// Runs one small compute shader without a display and verifies its output.
#include "gpu/device.h"
#include <cstddef>
#include <cstdio>

#include "fill.h" // generated; needs the types above

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr uint32_t count = 1000;
constexpr uint64_t gpu_timeout_ns = 5'000'000'000;

struct Push {
    VkDeviceAddress output;
    uint32_t count;
    uint32_t pad;
};

struct Objects {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
};

bool run(const lw::Device &d, Objects *o) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = count * sizeof(uint32_t);
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    REQUIRE(vkCreateBuffer(d.device, &bci, nullptr, &o->buffer) == VK_SUCCESS);

    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(d.device, o->buffer, &need);
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(d.physical, &props);
    constexpr VkMemoryPropertyFlags want =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = props.memoryTypeCount;
    for (uint32_t i = 0; i < props.memoryTypeCount && type == props.memoryTypeCount; i++)
        if ((need.memoryTypeBits & (1u << i)) &&
            (props.memoryTypes[i].propertyFlags & want) == want)
            type = i;
    REQUIRE(type < props.memoryTypeCount);

    VkMemoryAllocateFlagsInfo flags{};
    flags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.pNext = &flags;
    mai.allocationSize = need.size;
    mai.memoryTypeIndex = type;
    REQUIRE(vkAllocateMemory(d.device, &mai, nullptr, &o->memory) == VK_SUCCESS);
    REQUIRE(vkBindBufferMemory(d.device, o->buffer, o->memory, 0) == VK_SUCCESS);

    VkShaderModuleCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    sci.codeSize = sizeof fill_spv;
    sci.pCode = fill_spv;
    REQUIRE(vkCreateShaderModule(d.device, &sci, nullptr, &o->shader) == VK_SUCCESS);

    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo lci{};
    lci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    lci.pushConstantRangeCount = 1;
    lci.pPushConstantRanges = &range;
    REQUIRE(vkCreatePipelineLayout(d.device, &lci, nullptr, &o->layout) == VK_SUCCESS);

    VkComputePipelineCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pci.stage.module = o->shader;
    pci.stage.pName = "main";
    pci.layout = o->layout;
    REQUIRE(vkCreateComputePipelines(d.device, VK_NULL_HANDLE, 1, &pci, nullptr, &o->pipeline) ==
            VK_SUCCESS);

    VkCommandPoolCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpi.queueFamilyIndex = d.queue_family;
    REQUIRE(vkCreateCommandPool(d.device, &cpi, nullptr, &o->pool) == VK_SUCCESS);
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = o->pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    REQUIRE(vkAllocateCommandBuffers(d.device, &cai, &cmd) == VK_SUCCESS);

    VkBufferDeviceAddressInfo address{};
    address.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    address.buffer = o->buffer;
    const Push push{vkGetBufferDeviceAddress(d.device, &address), count, 0};

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    REQUIRE(vkBeginCommandBuffer(cmd, &begin) == VK_SUCCESS);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, o->pipeline);
    vkCmdPushConstants(cmd, o->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, &push);
    vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                         1, &barrier, 0, nullptr, 0, nullptr);
    REQUIRE(vkEndCommandBuffer(cmd) == VK_SUCCESS);

    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    REQUIRE(vkCreateFence(d.device, &fci, nullptr, &o->fence) == VK_SUCCESS);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    REQUIRE(vkQueueSubmit(d.queue, 1, &submit, o->fence) == VK_SUCCESS);
    REQUIRE(vkWaitForFences(d.device, 1, &o->fence, VK_TRUE, gpu_timeout_ns) == VK_SUCCESS);

    void *mapped = nullptr;
    REQUIRE(vkMapMemory(d.device, o->memory, 0, VK_WHOLE_SIZE, 0, &mapped) == VK_SUCCESS);
    const uint32_t *values = static_cast<const uint32_t *>(mapped);
    for (uint32_t i = 0; i < count; i++)
        REQUIRE(values[i] == i * 3 + 1);
    return true;
}

} // namespace

int main(int argc, char **argv) {
    lw::Device d;
    if (!lw::device_create(&d, {.validation = true, .name = argc > 1 ? argv[1] : nullptr}))
        return 1;
    std::printf("gpu: %s\n", d.name);
    Objects o;
    const bool passed = run(d, &o);
    vkDeviceWaitIdle(d.device);
    vkDestroyFence(d.device, o.fence, nullptr);
    vkDestroyCommandPool(d.device, o.pool, nullptr);
    vkDestroyPipeline(d.device, o.pipeline, nullptr);
    vkDestroyPipelineLayout(d.device, o.layout, nullptr);
    vkDestroyShaderModule(d.device, o.shader, nullptr);
    vkDestroyBuffer(d.device, o.buffer, nullptr);
    vkFreeMemory(d.device, o.memory, nullptr);
    const bool clean = lw::device_destroy(&d);
    return passed && clean ? 0 : 1;
}
