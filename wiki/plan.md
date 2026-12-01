---
type: reference
status: current
updated: 2026-12-01
related: [vision.md, decisions/0002-cpp20.md, decisions/0003-agent-first-headless.md, experiments/0001-forest.md]
---
# Development plan

Approved by the owner. Only the next two phases are detailed; later ones stay one line until
they are near. A phase ends only when its exit test passes.

## Agent interface

One binary and one command protocol. The later human editor is a client of the
same protocol, with no private path into the engine.

**Batch run**

    lightwind run --scene forest.scene --seed 1 --frames 600 --capture 120,600 --out runs/x

- `report.json`: CPU and GPU time per plugin, RAM and VRAM, budget violations,
  validation errors, frame-time percentiles
- PNG captures from named cameras, plus debug views such as depth and normals
- Exit code: nonzero for any error or broken budget

**Live session**: JSON lines over stdin/stdout, with commands to describe, load,
step, set, swap, query, capture and stop. `describe` lists every plugin, parameter
and command, so an agent can discover the engine from the engine.

**Rules**

- Fixed timestep, explicit seeds, recorded input.
- Images are compared with a tolerance, since GPUs and drivers differ.
- Performance runs and capture runs are separate, so readback cannot distort timing.

## Safety limits

Limits come from the machine and settings, never constants. Frame cap, RAM and VRAM caps, run timeout, bounded GPU work and a temperature
stop. Long stress tests need the owner's consent.

## Phases

### 0. Gate (done 2026-12-01)

Git, CMake and Slang. One `./check` command: builds without warnings, runs tests,
sanitizers and Vulkan validation.

**Exit:** `./check` passes on a trivial program, and fails when given a planted
memory error, a planted warning and a planted validation error.

### 1. Core and agent interface

Arenas, plugin lifetimes, schedule, offscreen Vulkan, timings, report, captures,
safety limits. Select the GPU explicitly: the integrated one is listed first here.
One test plugin draws an image.

**Exit:** with no display connection, an agent runs a scene, reads the report and
image, edits and hot-swaps the plugin, sees the change, and unloads it with no
tracked memory left. A planted budget violation fails the run.

### Later

| # | Phase | Done when |
|---|---|---|
| 2 | Terrain | It streams within its memory budget while the camera travels |
| 3 | Forest | The [forest experiment](experiments/0001-forest.md) has a result, including light, wind and atmosphere |
| 4 | Human viewer | The owner can fly through the forest live |
| 5 | Physics | A body walks the terrain and collides with trees |
| 6 | Interaction | Objects can be moved, and grass and wind respond to bodies |
| 7 | Biomes | Desert and grassland come from the same systems |
| 8 | Buildings and creation | One building can be entered; scope of creation decided first |
| 9 | Human editor | A person can do through it what an agent can |
| 10 | Community release | A new agent builds a small scene from the docs alone |
| 11 | Destruction | Designed when we reach it |

A minimal window may move earlier: the owner must judge feel during phase 3.
