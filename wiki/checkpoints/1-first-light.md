---
type: reference
status: current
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

## Result (2026-12-01): reached

RTX 3050 Laptop, release build, 1920x1080, 4x MSAA, 2392 frames over five cameras:

    lightwind run --scene scenes/first_light.scene --frames 2400 --measure

| | Measured | Budget |
|---|---|---|
| GPU frame, median | 4.62 ms | 16.6 ms |
| GPU frame, 99th percentile | 5.12 ms | 16.6 ms |
| Terrain and shadows, p99 | 4.54 ms | 10 ms |
| Atmosphere, p99 | 0.26 ms | 1.5 ms |
| Tone mapping, p99 | 0.79 ms | 1 ms |
| VRAM | 387 MiB | 3072 MiB |
| RAM | 361 MiB | half of what was free |

On the integrated Radeon (100 frames, validation on): median 20.2 ms, p99 24.2 ms. It works
there, below the floor, and misses the budget.

All six exit tests pass; `./check` runs tests 2 to 6. Test 1 was run by hand: the window
opened on the default GPU for 240 frames and with the NVIDIA one named for 120, and closed
cleanly. **The owner has not judged it yet.**

## Known faults

- Game content was mixed into engine code; fixed by [the separation](../plan-separation.md). See [0010](../decisions/0010-engine-game-separation.md).
- Shade and bounced light use constants tuned by eye.
- Near ground is soft and has no plants. River edges step at 4 m.
- Mesh cracks are excluded by arithmetic, not by a test. No image is compared to a reference.
- The summit has little relief at its scale: the land tops out near 1 km.
- Shadow slices lag the sun by 16 frames. Wave noise repeats.
- Plugins are linked in. Resource ids are visible to all, so undeclared access is not stopped.
- The viewer is untested beyond opening: input and resizing have no automated test.
