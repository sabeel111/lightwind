---
type: decision
status: accepted
updated: 2026-12-01
related: [0001-plugin-architecture.md, ../vision.md, ../plan.md]
---
# 0010: The engine and the game are separate

## Context

Checkpoint 1 put game content into engine code: the island's shape and size, terrain
colors, player movement. The owner requires that they are never mixed.

## Decision

**The engine knows how; the game says what.** Games depend on the engine. The engine never
depends on, names or contains a game.

## Consequences

- The existing mixture is a defect, to be fixed before new features.
- The gate must reject engine code that includes anything from a game.
- Proof: a second, different game runs without changing a line of engine code.
