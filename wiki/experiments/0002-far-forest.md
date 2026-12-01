---
type: experiment
status: planned
updated: 2026-12-01
related: [../research.md, 0001-forest.md, ../plan.md]
---
# 0002: What is a distant tree?

Proposed.

## Question

Which far representation keeps a moving forest's look at the lowest cost?

## Candidates

1. **Impostors:** views of each species chosen by direction.
2. **Crossed proxies:** three planes with baked normals, area-conserving dither and
   grazing correction, after NVIDIA 2026 but rasterized.
3. **Voxel bricks:** small bricks with a normal distribution per voxel.
4. **Light aggregates:** one SGGX lobe and density per canopy block. The full published
   method is out: its forest takes 1.06 GB and hours to precompute.

## Method

One species, then three. Compare each with a supersampled render of the full geometry
at several distances, sun angles and wind strengths, using the same cameras. Measure
GPU time, total memory including scratch, coverage, mean brightness, image error, flicker between frames, and error across the switch.

## Kill criteria

A candidate dies if the owner sees the switch, if it cannot carry gusts by matching the motion mean and variance of the full tree, or if another
is better on both cost and error.

No temporal denoiser may be used to hide a switch.

## Result

Not started.
