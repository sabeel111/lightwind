---
type: decision
status: accepted
updated: 2026-12-01
related: [0005-budget-and-safety.md, ../hardware.md, ../plan.md]
---
# 0007: Scale with the machine

## Context

Lightwind is not built for one laptop. A capable machine should use its resources
to run better.

## Decision

The budget in [0005](0005-budget-and-safety.md) is the floor: what must run well on
minimum hardware. It is not a ceiling. Engine code never hard-codes a machine,
vendor or memory size.

## Consequences

- Limits are inputs derived from the machine and settings. The 0005 values are the
  floor profile, and safety limits are configurable.
- More CPU cores, VRAM or GPU speed should buy higher frame rate, resolution,
  distance or density, not sit idle.
- Simulation results must not depend on the quality level.
- Only the development machine is tested so far. Claims about other hardware need
  measurements from it.
