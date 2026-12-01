---
type: reference
status: current
updated: 2026-12-01
related: [plan.md, decisions/0010-engine-game-separation.md, decisions/0012-multiplayer.md]
---
# Plan: separate engine and game

## Shape

    engine/   core, gpu, world, render, plugins, content, game (the interface), shaders
    apps/     lightwind (headless) and lightwind-view: run any game, know none
    games/    one directory each: world.txt, materials.txt, *.scene, game.cpp

- **world.txt:** size, coast, ranges, hills, erosion, rivers, moisture. The engine erodes.
- **materials.txt:** layers with colors, and rules over wetness, height, slope and rivers.
- **game.cpp:** built as a shared library behind a small C interface. Its whole state is one
  plain block the engine owns, stepped at a fixed 60 Hz from an input record. That block can
  be copied, compared, saved and sent: the way left open for multiplayer.

## Exit tests

1. From its text, First Light's world is bit for bit the one from before the split.
2. Its frames look the same to the eye, and stay in budget.
3. A second game, a desert, is added in a commit that touches only `games/`.
4. The gate fails if engine or apps name a game, or a game includes anything of the engine
   except the interface. Both are proved by planting a violation.
5. Every game, stepped twice with the same input, ends in an identical state.
6. `./check` passes.
