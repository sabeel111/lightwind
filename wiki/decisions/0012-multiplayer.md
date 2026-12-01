---
type: decision
status: accepted
updated: 2026-12-01
related: [0011-engine-first-ambition.md, ../plan.md]
---
# 0012: Multiplayer

## Context

The owner expects the next generation of games to be connected.

## Decision

The engine supports multiplayer. The design target is 64 players. Networking is not built now; the engine
leaves a way to add it easily. The method is not decided.

## Consequences

Simulation and presentation are separate, and the simulation runs at a fixed step without a
GPU, so that a server can run it. State must be able to be saved, compared and sent.
