---
type: reference
status: current
updated: 2026-12-01
related: [plan.md, decisions/0011-engine-first-ambition.md, decisions/0014-optimization-run.md, decisions/0015-interactable-world.md, systems/games.md]
---
# Plan: positions and objects

What physics will stand on. No physics here.

## Positions

A position is a 64 m cell (three int32) and an offset within it (three floats): about 0.004 mm
everywhere, out to over 100 million km. Differences between positions are plain floats. The
GPU sees only positions relative to the camera's cell.

**Exit:** a walk 100 km out matches the same walk at the centre. The world rendered 100 km
away matches the world rendered at the centre.

## Objects

**Untouched objects are not stored.** Each 64 m cell is generated from the seed and a game's
`objects.txt` whenever needed, into blocks of 64 objects laid out for SIMD and the GPU. Loaded
cells are only a cache. **A touched object becomes loose:** one record in a list, which is all
that is saved, compared or sent. Ids come from the cell and slot, so that every machine can
agree (unproven: see [gaps](gaps.md)).

**Exit:**
1. Loading, unloading and reloading gives the same objects, with changes kept.
2. Results never depend on which cells happen to be loaded.
3. Replays with 64 players picking up and putting down objects end identical, objects included.
4. Games define kinds in text. A player can see, take, carry and put down an object.
5. Budget: at most 32 bytes a resident object. Finding what a player points at, under 10
   microseconds when loaded. Objects plugin under 3 ms GPU at 1080p on the floor.

## Optimization runs

Benchmarks first, then changes, with every result recorded here.

## Result (2026-12-01): done

RTX 3050 Laptop and Ryzen 5 5600H, release build, 1080p, 1200 frames over five cameras unless
said otherwise. Commands: `build/release/bench` and `lightwind run --game games/first_light
--frames 1200 --measure`.

| Exit | Result |
|---|---|
| Far walk | 100,000 steps at 0, 102 km and 1,280,000 km: bit for bit the same |
| Far render | 0 of 1,920x1080 pixels differ 100 km away, in five views; one is in the gate |
| Cache never shows | 3,000 random searches and changes, against a cache that keeps forgetting |
| Replay | 64 players, objects included, identical; one run saved and restored half way |
| Bytes an object | 30.8 (budget 32); untouched and unloaded: 0; touched: 48 and its links |
| Looking | 0.6 to 0.9 us (budget 10) |
| Objects plugin, GPU | 0.07 ms median, 0.19 p99 (budget 3) |

### Optimization run

| Tried | Before | After | Kept |
|---|---|---|---|
| Blocks of 32, not 64 | 36.4 bytes, look 0.51 us | 30.8 bytes, look 0.61 us | yes |
| Skip material layers that do not show | terrain 4.96 ms | 5.02 ms | no |
| One land sample for each candidate | load 21.2 us a cell | 18.8 us | yes |
| Do not visit cells off screen | objects CPU 1.24 ms, p99 6.4 | 0.07 ms, p99 1.0 | yes |
| **Draw terrain nearest first** | **terrain 5.02 ms** | **2.90 ms** | yes |
| Fine noise only near | 2.90 ms | 3.06 ms | no |
| Anisotropy 4, not 8 | p99 4.56 ms | p99 3.86 ms | no: it costs quality |

Frame: 5.83 ms median, 8.07 p99 before the foundations; **3.93 and 5.12 after**, with objects.
Integrated Radeon: 20.2 ms median in checkpoint 1; 15.4 now (p99 22.6, over the budget).

Position formats, to metres from a camera: cells 1.5 ns, doubles 2.3 ns, fixed point 3.9 ns,
objects in blocks 0.32 ns.

Eight times the density: 0.45 ms GPU median and 1.03 p99, within budget.

## Known faults

- Loading took up to 1 ms a frame on the main thread; now [jobs](plan-jobs-physics.md) do it. The Radeon's CPU spike of 40 ms was explained later: see [jobs](plan-jobs-physics.md).
- At most 65,536 changed objects, kept for ever. At most 131,072 drawn of each mesh.
- Objects cast no shadows, do not collide, and fall nowhere: that is for physics.
- Carried objects can pass through each other. Two players can hold the same object.
- Reach and size are spheres, even for logs and slabs.
- Player input, picking up and highlighting were tested by replay and not by hand.
