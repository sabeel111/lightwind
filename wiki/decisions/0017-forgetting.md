---
type: decision
status: accepted
updated: 2026-12-01
related: [0015-interactable-world.md, ../plan-jobs-physics.md]
---
# 0017: What the world remembers

## Context

Physics moves many objects, and every moved object was kept for ever.

## Decision

Anything a player moved by hand is kept. Small things that were only knocked about return to
their place when nobody is near.

## Consequences

Large things that were knocked are kept. "Near" is decided by the simulation, never by the
camera or the cache, so that replays agree.
