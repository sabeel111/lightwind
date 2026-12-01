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
2. **Voxel bricks:** small bricks with a normal distribution per voxel.
3. **SGGX aggregates:** one distribution and density per block of canopy.

## Method

One species, then three. Compare each with a supersampled render of the full geometry
at several distances, sun angles and wind strengths, using the same cameras. Measure
GPU time, memory, image error, flicker between frames, and error across the switch.

## Kill criteria

A candidate dies if the owner sees the switch, if it cannot follow wind, or if another
is better on both cost and error.

## Result

Not started.
