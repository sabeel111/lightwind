---
type: reference
status: current
updated: 2026-12-01
related: [plan.md, systems/objects.md, decisions/0013-jolt.md, decisions/0014-optimization-run.md, decisions/0012-multiplayer.md]
---
# Plan: jobs, then physics

## Part 1: one job system

Every core, one pool, no other threads except the watchdog.

- A bounded queue for each of two priorities: frame work, and background work that may hold at
  most half the workers, so loading never starves a frame.
- `jobs_for` splits a range; the caller works too, and helps while it waits. Nesting is allowed.
- Single jobs with a group to wait on: the shape Jolt needs.
- **Results never depend on the number of threads or the order they run in.**
- Users: world generation, object loading in the background, drawing preparation.

**Exit:**
1. Every item runs exactly once, under nesting, full queues and one thread. Clean under TSan.
2. With 1, 2 and all threads: the same world, the same replay, the same image.
3. Flying at 110 m/s, loading costs the main thread under 0.3 ms a frame at the 99th percentile.
4. The 40 ms spike seen on the Radeon at eight times the density is explained.
5. An optimization run: overhead, scaling, and every attempt recorded.

## Part 2: Jolt (not started)

1. Pin a release; build it with our flags where it allows, our allocator and our jobs.
2. **Awake means loose.** Untouched objects give physics static shapes near players only. Being
   pushed makes an object loose; coming to rest lets it sleep, still loose.
3. Terrain as height field tiles around each group of bodies, made from the world.
4. Positions: each active region simulates around its own origin cell, in floats. Two regions
   that meet merge. Experiment before choosing between that and Jolt's doubles.
5. Characters that walk, climb slopes and push. Carrying becomes a joint, with strength.
6. The simulation stays a fixed step, without a GPU, identical in replay, and can be saved.

**Exit:** things fall, roll, stack and collide; a player stands on a boulder and cannot lift it;
replay with 64 players is identical; 1,000 awake bodies under 4 ms a tick on the Ryzen 5 5600H.
