---
type: system
status: current
updated: 2026-12-01
related: [world.md, device.md, ../checkpoints/1-first-light.md]
---
# Engine and rendering

**Engine** (`engine/render/engine.h`): two frames in flight, one bindless set, one pipeline
layout with 128 bytes of push constants, GPU time per plugin. Shaders get one pointer to
`Frame`, which mirrors `FrameData` and holds only vec4s so that layouts agree.

**GPU memory** (`engine/gpu/memory.h`): each resource is charged to the VRAM cap before it is
allocated, and leaks are reported at exit. One allocation per resource.

**Plugins** (`engine/plugins/`): `update` runs outside the scene pass and `draw` inside. Order
comes from declared reads and writes; a cycle is refused.

| Plugin | Does |
|---|---|
| atmosphere | Hillaire 2020: four tables, the sky, the sun |
| terrain | Quadtree of 33x33 grids that morph between levels; materials; water; a sun shadow map of the whole world, one sixteenth a frame |
| tonemap | ACES fit, with noise against banding |

A grid vertex is fully morphed before the next level starts. With `reach` 2.6 that needs
morphing to begin at 0.77 of the range or later; it begins at 0.79. Keep them in step.
Culling bounds start at 64 m cells whatever the leaf size is.

**Costs:** see [the checkpoint](../checkpoints/1-first-light.md). Slow per-pixel noise was
replaced by a 512 texel tileable texture; before that the terrain took up to 27 ms.
