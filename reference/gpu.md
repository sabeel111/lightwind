# GPU architecture

## Simpler GPU APIs [P, parts machine-summarized]

[No Graphics API](https://www.sebastianaaltonen.com/blog/no-graphics-api/) and its
[library](https://github.com/sebbbi/NoGraphicsAPI)

- A shader receives one 64-bit pointer to a struct. Structs are shared by C++ and Slang.
- The CPU writes small data straight into GPU memory; large data is copied.
- Barriers describe producers and consumers, not lists of resources.
- Needs descriptor heap, mesh shaders and untyped pointers: "Vulkan 1.4 alone is
  insufficient." Its September 2026 driver list supports NVIDIA Turing and newer and
  RDNA 3 and 4, but **not RDNA 2 on Windows**. Intel Arc unverified.

## Visible geometry

- [Bevy 0.15 virtual geometry](https://jms55.github.io/posts/2024-11-14-virtual-geometry-bevy-0-15/)
  [P, parts machine-summarized]: on an RTX 3080, 4.97 to 0.93 ms on its bunny scene.
  Clusters under 64 pixels go to software rasterization. Two-pass occlusion. Packed
  visibility IDs overflowed at 2^25 clusters, which is a trap for us at forest scale.
- [CuRast](https://arxiv.org/html/2604.21749v2) [Q]: says Nanite's software path
  averages about three times hardware throughput.

## Ray tracing scale [Q]

Mega Geometry offers cluster and partitioned acceleration structures on Vulkan.
Tom's Hardware measured a 21-24% cost when enabled on an RTX 5090.

## This machine's RTX 3050, driver 615.78.08 [M]

Reported: mesh shaders, 64-bit buffer and image atomics, sparse residency, timeline
semaphores, descriptor heap, untyped pointers, device address commands, unified image
layouts, opacity micromaps (EXT, KHR), NV cluster and partitioned acceleration structures,
invocation reorder, memory budget.

Not reported: `VK_AMDX_shader_enqueue` (work graphs), `VK_KHR_cluster_acceleration_structure`.

An extension being reported says nothing about its speed, or whether it is emulated.
