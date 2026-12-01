---
type: system
status: current
updated: 2026-12-01
related: [rendering.md, ../checkpoints/1-first-light.md]
---
# World generation

`engine/world/`. A world from a recipe and a seed, deterministic, about 13 s here, cached in
`build/` by a hash of both. Recipes come from [games](games.md). Change `file_version` whenever generation changes.

1. **Drain:** priority flood from the sea gives every cell a receiver and an order. A little
   chance when choosing the way down hides the grid's eight directions.
2. **Erode:** implicit stream power (Braun and Willett), a talus limit, and soil creep. At 256,
   then 512, then 1024 cells a side.
3. **Refine** to 4096 (4 m), then **carve** smoothed river paths: bed, bank, valley floor.
4. **Fields:** height and water (16 bit), normal, and material: flow, moisture, sky
   visibility, nearness to a river.

`tests/test_world.cpp`: never uphill, rivers only grow, all rain arrives at an outlet, two
generations match bit for bit. Determinism across compilers or machines is not tested.
Peak RAM about 450 MB.
