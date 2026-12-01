---
type: system
status: current
updated: 2026-12-02
related: [objects.md, games.md, jobs.md, ../decisions/0013-jolt.md, ../decisions/0017-forgetting.md, ../plan-jobs-physics.md]
---
# Physics (`engine/physics/physics.h`)

Jolt is named only in `physics.cpp`. It uses our [jobs](jobs.md), doubles, and positions from
the centre of the world.

**What is simulated.** Only what is near the places a game attends to in each step: cells within
one of them wake, and rest again beyond two. Everything untouched there is a still body.

**Coming loose.** Struck hard enough for its weight, or pulled, an object becomes
[loose](objects.md) and moves. That blow passes through it for one step, and momentum is shared;
otherwise it would be a wall. Wakes come from many threads, so they are sorted before use.

**Forgetting.** Small things that were only knocked go back when no one is within five cells of
where they lie or grew. What a hand moved, and what is heavy, stays. When records are nearly
full, heavy ones go too; when full, nothing more comes loose.

**People** are capsules moved by `walk`. **Holding** is a spring with limited strength, so
weight decides what can be lifted. Both keep their state in the game.

**Order.** The game steps first, then physics. Nothing may depend on threads, the cache, the
order of Jolt's tree, or of our lists: sort, or break ties by id. That rules out Jolt's
`LinearCast`.

**Saving.** `physics_save` with the objects' records is everything. Bodies are made again with
the same ids, then Jolt's state is restored.

**Adding to a kind:** `solid`, `friction`, `bounce`, `mass` in `objects.txt`.

Budget: 4 ms for 1,000 awake. Measured: 0.65. Costs and faults: [the result](../plan-jobs-physics.md).
