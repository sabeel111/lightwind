---
type: system
status: current
updated: 2026-12-01
related: [games.md, world.md, rendering.md, ../plan-foundations.md, ../decisions/0015-interactable-world.md]
---
# Positions and objects

## Positions (`engine/core/position.h`, `engine/game/game.h`)

A 64 m cell and an offset in it. Move with `lw_move`, never by adding to `local`. The GPU gets
x and z from the corner of the camera's cell, and `Frame.origin` to look things up in the world.

## Objects (`engine/objects/objects.h`)

**Truth:** `loose`, one 48-byte record for each object ever touched. It is all that is saved,
compared or sent. **Cache:** everything else. A cell is generated from the seed and the game's
kinds when asked for, and forgotten by a clock hand when room is needed. A result must never
depend on the cache; `lightwind replay` gives its second run a tiny one to prove it.

Blocks hold 32 objects of one cell, one array for each property; the GPU uses the same layout.
Ids are made from cell and slot, so machines agree if they generate the same world. That is
unproven beyond one machine and compiler: see [gaps](../gaps.md). Ties in distance go to the lower id.
Do not keep a pointer into a block while asking for another cell.

Changing how cells are generated changes which object an id means: old saves break.

## Drawing (`engine/plugins/objects.cpp`)

Blocks on screen are copied to the GPU when they change. A compute shader drops objects that
are off screen or too small, and fills indirect draws for four shapes in two levels of detail.

Budget and cost: see [the result](../plan-foundations.md).
