---
type: experiment
status: planned
updated: 2026-12-01
related: [../vision.md, ../plan.md, ../hardware.md]
---
# 0001: One dense forest

Agreed with the owner: one dense forest on real terrain, with wind, a moving sun
and atmospheric effects, tested on the RTX 3050 as minimum hardware.

## Question

Can rendering cost follow visible pixels instead of the number of trees, while
the forest feels alive?

## Kill criteria (proposed)

- Frame time climbs with the total at 10k, 100k and 1M trees, same view.
- Distant trees visibly shimmer or pop.
- The owner watches it and it does not feel alive.

## Budget

See [0005](../decisions/0005-budget-and-safety.md). Not measured.

## Method

Atmosphere: sky and aerial haze, ground fog, and sunlight through the canopy.
Add each piece with its own measured cost; rain and clouds come later.

Order: terrain, one tree, many trees, light and shadow, wind, atmosphere.

## Result

Not started.
