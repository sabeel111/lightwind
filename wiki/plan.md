---
type: reference
status: draft
updated: 2026-12-01
related: [vision.md, research.md, decisions/0003-agent-first-headless.md, decisions/0005-budget-and-safety.md, decisions/0007-hardware-scaling.md, experiments/0001-forest.md, experiments/0002-far-forest.md]
---
# Development plan

The direction and phase order were approved. This detailed version, from phase 1 on,
is **proposed** and rests on the [research](research.md). A phase ends only when its
exit test passes. Later phases are revised by what earlier ones measure.

## Agent interface

One binary and one command protocol. The later human editor is a client of the same
protocol, with no private path into the engine.

    lightwind run --scene forest.scene --seed 1 --frames 600 --capture 120,600 --out runs/x

- `report.json`: CPU and GPU time per plugin, RAM and VRAM, budget violations,
  validation errors, frame-time percentiles
- PNG captures from named cameras, plus debug views such as depth and normals
- Exit code: nonzero for any error or broken budget
- **Live session:** JSON lines over stdin and stdout: describe, load, step, set, swap,
  query, capture, stop. `describe` lists every plugin, parameter and command.
- Fixed timestep, explicit seeds, recorded input, assertions checked every tick.
- Images are compared with a tolerance, since GPUs and drivers differ.
- Performance runs and capture runs are separate, so readback cannot distort timing.

## Safety limits

Limits come from the machine and settings, never constants. Frame cap, RAM and VRAM
caps, run timeout, bounded GPU work and a temperature stop. Long stress tests need the
owner's consent.

## Phase 0: Gate (done 2026-12-01)

`./check` builds without warnings, runs tests, sanitizers and validation, and catches
planted bugs. See [gate](systems/gate.md).

## Phase 1: Core and agent interface (in progress)

Reached [checkpoint 1](checkpoints/1-first-light.md). Done: steps 1, 2, 3 (without an upload
ring), 5 and 6. Step 4 lacks hot swap. Step 7 is not started. Of phase 2, the terrain,
rivers, sky and window are done early; streaming is not.

1. **Memory:** arenas by lifetime, hard caps, generation-checked handles, poisoned frees.
2. **Safety:** machine probe, caps, timeout, temperature stop, device choice by option.
3. **GPU memory:** suballocated heaps, buffer addresses, upload ring, deferred frees.
4. **Plugins:** C interface, declared reads, writes and budgets, schedule, hot swap.
5. **Frame:** offscreen image, GPU timestamps, fixed timestep.
6. **Run and report:** batch command, report, captures, exit codes.
7. **Live session:** JSON lines.

**Exit:** with no display connection, an agent runs a scene, reads the report and
image, edits and hot-swaps a plugin, sees the change, and unloads it with no tracked
memory left. Planted failures are caught: budget, leak, stale handle, timeout, and a
plugin that writes what it did not declare.

## Phase 2: Terrain

1. Heightfield tiles, quadtree levels, crack-free edges, GPU culling.
2. Streaming by position and direction within a fixed memory budget.
3. Material layers from slope, height and moisture.
4. Offline drainage: rivers carve the heightfield, and flow and moisture are kept as
   fields that banks, materials and plants read.
5. Sky from Hillaire 2020, and a moving sun.
6. A minimal window for the owner to look, with no editor.

**Exit:** a scripted 10 km flight stays in budget, with no cracks, no missing tiles in
view and no frame over twice the budget.

## Phase 3: One tree, then a forest

1. Species recipe: extended Weber-Penn parameters in text, generated offline from a seed.
2. Mesh clusters and leaf-preserving levels of detail, with coverage tested at each.
3. Visibility buffer, GPU culling, two-pass occlusion.
4. Placement from terrain fields, with compact instance records.
5. [Experiment 0002](experiments/0002-far-forest.md) chooses the far representation.

**Exit:** 10k, 100k and 1M trees, same view: frame time does not climb with the total.

## Phase 4: Light and air

1. Sun shadows: near cascades, far heightfield.
2. Leaf transmission and ground bounce from sky and sun probes.
3. Froxel fog, light shafts through the canopy, cloud shadows.

**Exit:** a full day cycle within budget, with no visible shadow or light popping.

## Phase 5: Wind and aliveness

1. Wind field: direction, moving noise, vorticles.
2. Tree bones, merged with distance and fitted to motion statistics; grass blades, leaves, fog and particles read the same field.
3. Motion carried into the far representation.

**Exit:** [experiment 0001](experiments/0001-forest.md) has a result, and the owner
says whether the forest feels alive.

## Later

| # | Phase | Done when |
|---|---|---|
| 5b | Water | Rivers and lakes follow the drainage fields, within a budget set when terrain is measured |
| 6 | Biomes | Desert and grassland come from the same systems, with natural transitions |
| 7 | Physics | A body walks the terrain and collides with trees |
| 8 | Interaction and weather | Grass, wind and water respond to bodies and rain |
| 9 | Human interface | A person can inspect and edit all an agent can |
| 10 | Buildings and creation | One building can be entered; scope of creation decided first |
| 11 | Stable version | Targets met, also measured on other people's hardware, AMD and NVIDIA |
| 12 | Community | Contribution terms written, then contributions open |
| 13 | Destruction | Designed when we reach it |
