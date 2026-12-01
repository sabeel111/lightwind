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
that is saved, compared or sent. Ids come from the cell and slot, so every machine agrees.

**Exit:**
1. Loading, unloading and reloading gives the same objects, with changes kept.
2. Results never depend on which cells happen to be loaded.
3. Replays with 64 players picking up and putting down objects end identical, objects included.
4. Games define kinds in text. A player can see, take, carry and put down an object.
5. Budget: at most 32 bytes a resident object. Finding what a player points at, under 10
   microseconds when loaded. Objects plugin under 3 ms GPU at 1080p on the floor.

## Optimization runs

Benchmarks first, then changes, with every result recorded here.
