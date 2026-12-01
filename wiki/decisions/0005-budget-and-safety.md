---
type: decision
status: accepted
updated: 2026-12-01
related: [0007-hardware-scaling.md, ../plan.md, ../hardware.md, ../experiments/0001-forest.md]
---
# 0005: Budget and safety limits

## Context

The RTX 3050 with 4 GiB of VRAM is the minimum hardware, and it is also a laptop
the owner uses for other work.

## Decision

- Budget: 1920x1080 native, 16.6 ms per frame, at most 3 GiB of VRAM.
- The core enforces a frame cap, RAM and VRAM caps, a run timeout, bounded GPU
  work and a temperature stop. Long stress tests need the owner's consent.

## Consequences

Not implemented yet; the limits belong to phase 1. No budget has been measured.
