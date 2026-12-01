# Chlorophyll

An independent engine shown on YouTube. The owner admires its dense forests. Its author's
description, given to us by the owner on 2026-12-01 [S]; we have not seen the video.

- 10 million trees over 15 km2, without much added cost besides shading.
- Below a screen footprint, **instance data leaves the GPU**. Only the tile's voxel
  hierarchy is traversed, and **the whole tile renders as one aggregate**.
- The cost: each proxy tile is unique, so it takes VRAM and disk. Tiles stream in and out.
- Tiles are **built on the player's machine**. Releases stay small, and weaker machines
  can get another representation, such as a purely 2D one.

## What it means for us

- Aggregating by **tile** rather than by tree removes far instances altogether.
- Building locally suits our [platform goal](../wiki/decisions/0009-platforms.md): the same
  forest, represented for each machine.
- Unknown: hardware, frame time, tile size, build time, and whether far tiles move in wind.
