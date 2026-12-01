---
type: reference
status: current
updated: 2026-12-01
related: [experiments/0001-forest.md]
---
# Hardware

The development machine, not the only target. The RTX 3050 is the floor: see
[0007](decisions/0007-hardware-scaling.md).

- CPU: AMD Ryzen 5 5600H, 12 threads, 16 MiB L3
- Discrete GPU: NVIDIA GeForce RTX 3050 Mobile (GA107M)
- Integrated GPU: AMD Radeon Vega (Cezanne)
- System memory visible to Linux: 13 GiB
- OS: Omarchy Linux

## GPU facts

Read with `nvidia-smi` and `vulkaninfo` on 2026-12-01.

| | RTX 3050 Laptop | Radeon (RADV RENOIR) |
|---|---|---|
| Device-local heap | 4.00 GiB, dedicated | 5.83 GiB, shared system RAM |
| Vulkan | 1.4.351, driver 615.78.08 | 1.4.354 |
| Mesh shaders | yes | not reported |
| Ray query, ray tracing pipeline | yes | not reported |
| Device-generated commands | yes | yes |
| Descriptor heap, descriptor buffer | yes | yes |
| CPU-visible device memory | BAR1 reports 4096 MiB | yes |

- RTX PCIe maximum reported: gen 3, x16. Actual bandwidth is unmeasured.
- CPU: AVX2, 192 KiB L1d and 3 MiB L2 in total across 6 cores.
- Installed for the build: slangc 2026.18.2, Vulkan headers and validation layers
  1.4.363. Also present: clang 23.1.3, gcc 16.2.1, cmake 4.5.1, ninja.
