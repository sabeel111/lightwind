---
type: reference
status: draft
updated: 2026-12-01
related: [../plan.md, ../vision.md, ../systems/core.md, ../decisions/0003-agent-first-headless.md]
---
# Checkpoint 1: First Light

**A world you can open and move through:** a 16 km island with mountains, river-carved
valleys, a sea, a moving sun, a physical sky and haze. The same world runs headless, so an
agent can render it, measure it and judge the result.

## Design

| Part | Choice | Why |
|---|---|---|
| World | Generated from a seed: uplift and stream-power erosion at 256, 512, 1024, then refined to 4096 (4 m) and cached | Rivers are the cause of the terrain, not painted on it |
| Rivers | Smoothed flow paths carve beds and banks; water level and moisture become fields | Banks, water and materials agree |
| Streaming | None | The whole world is about 250 MB of textures; streaming is not yet needed |
| Mesh | CPU-selected quadtree, instanced grid, morphing between levels | Runs on every GPU here; no mesh shaders |
| Water | Surface is the higher of ground and water in the same mesh | No second geometry pass |
| Sky | Hillaire 2020: transmittance, multiple scattering, sky view, aerial volume | Physical, and cheap |
| Shadows | Sun visibility ray marched over the heightfield in compute, updated in slices | Long mountain shadows at low cost |
| GPU API | One bindless set, buffer addresses, dynamic rendering, Vulkan 1.3 | Simple, works on both GPUs here |
| Systems | Plugins with declared reads, writes and budgets; order derived | Decision 0001 |
| Window | SDL3, in a separate program | The engine stays headless |

## Steps

1. World generation, with tests that water always flows downhill.
2. GPU memory under the enforced VRAM cap; bindless set; pipelines.
3. Plugins and schedule; frame, timings.
4. Atmosphere, terrain, shadows, tone mapping.
5. `lightwind run`: images, `report.json`, exit codes.
6. `lightwind-view`: fly, walk, change the time of day.
7. Look at the images, fix what is wrong, repeat. Measure. Gate.

## Exit tests

1. One command opens the world in a window.
2. With no display, `lightwind run` writes images and a report on **both** GPUs, with
   zero validation errors.
3. On the RTX 3050 at 1080p: 99% of frames within 16.6 ms of GPU time, under 3 GiB.
4. A planted budget violation, and a VRAM cap set too low, each fail the run.
5. Every river cell drains to the sea. The same seed gives the same world.
6. `./check` passes, including the Windows compile of everything that is portable.

## Not in this checkpoint

Trees, grass, wind, clouds, physics, streaming, animated water beyond ripples, the live
agent session and hot swap. The last two remain required to finish phase 1.
