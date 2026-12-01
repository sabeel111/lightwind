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

## Result (2026-12-01): done

1. First Light's world from text matched the old one in all 201,326,592 bytes.
2. Frames are close but not identical: materials became general layers. Terrain shading costs
   more for it. GPU median 5.83 ms, p99 8.07 ms (1200 frames, 1080p, RTX 3050), from
   4.62 and 5.12 before. Within budget.
3. Red Desert was added in a commit touching only `games/red_desert/`. GPU median
   5.05 ms, p99 8.30 ms.
4. Three kinds of mixing are planted and caught on every run of the gate.
5. Both games replay identically with 64 players for 600 ticks.
6. `./check` passes.

## Known faults

- Past the edge of a world without a sea, ground and shadows smear into streaks.
- A world is always 4096 texels a side and always a heightfield from erosion.
- The sky is always Earth's. Noise patterns and water look are fixed in the engine.
- The gate finds mixing by name and by include. Content with neither could still slip in.
- Replay proves equal runs on one machine, not across machines or compilers.
- Games are trusted native code: a game can crash the engine.
