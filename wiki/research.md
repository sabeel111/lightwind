---
type: reference
status: draft
updated: 2026-12-01
related: [plan.md, vision.md, experiments/0001-forest.md, experiments/0002-far-forest.md]
---
# Research synthesis

What the [references](../reference/INDEX.md) mean for Lightwind. Our judgement, not
measurement. Every choice below is proposed until an experiment supports it.

| Area | Start with | Why | Alternative if it fails |
|---|---|---|---|
| Near and mid trees | Shared parts, mesh clusters, real leaf geometry, bones for wind | Memory falls with sharing; alpha-tested overdraw is avoided | Alpha-tested cards up close |
| Far trees | Undecided | Our main bet: [0002](experiments/0002-far-forest.md) | |
| Visibility | GPU culling, two-pass occlusion, visibility buffer | Shades what is seen | Software raster added only if measured faster |
| Terrain | Quadtree heightfield tiles with streaming | Simplest complete solution | Concurrent binary trees |
| Biomes | Hand-tuned rules over height, slope, moisture and soil | Same shape as BlackSpace's reported workflow | Erosion and ecosystem simulation |
| Wind | Base direction, moving noise, vorticles in one array | Shipped, cheap, simple | Small 3D fluid grid around the camera |
| Sun shadows | Near cascades plus a slowly updated far heightfield | Animated trees defeat caching | Ray traced near shadows |
| Indirect light | Sky and sun probes | Must fit the floor GPU | World-space radiance cascades; ray traced GI above the floor |
| Sky and fog | Hillaire sky, froxel fog, cloud shadow map | Scales by resolution and samples | |
| GPU memory | Buffer addresses, one root pointer, shared C++ and Slang structs | Simple and fast | |
| Descriptors | Core descriptor indexing | Descriptor heap is missing on RDNA 2 Windows drivers | Descriptor heap later |
| Physics | Jolt | Mature and in C++ | Box3D, unevaluated |

## What we will not start with

- **Work graphs:** not reported by the floor GPU.
- **Path tracing:** published forest results use far stronger GPUs.
- **Vendor-only ray tracing extensions:** at most an optional path above the floor.
- **Upscaling to reach the budget:** the [budget](decisions/0005-budget-and-safety.md) is native.

## Lessons

1. **Aggregates are the shared answer to distance.** Voxels, impostors and merged
   geometry all replace distant leaves with something that filters well.
2. **Readable beats realistic.** Art direction decides what a forest keeps far away.
3. **Wind works as structure, not vertices.** Bones and cages animate a few things;
   leaves follow.
4. **Moving foliage breaks caches.** Shadows, GI and BVHs each need a distance at
   which motion stops mattering.
5. **Agents pass shallow checks.** Verify runtime state every tick, and plant wrong
   implementations to prove the tests catch them.
6. **Check ID widths at forest scale.** Packed cluster IDs overflow silently.

## Where Lightwind could be new

One wind field read by every representation, so motion stays coherent as a tree turns
from leaves to clusters to aggregate. Nanite Foliage documents only a global wind
direction, and NVIDIA's work is rigid motion only. This is a hypothesis: absence in our
search does not prove nobody has done it.
