---
type: decision
status: accepted
updated: 2026-12-01
related: [0010-engine-game-separation.md, 0012-multiplayer.md, ../vision.md, ../plan.md]
---
# 0011: Engine first, and the mark to reach

## Context

The owner wants the engine's core designed and tested before a simulation game is made.

## Decision

- Core systems, such as physics, come before game features. Each is designed and tested.
- The target mark is to match and exceed the capabilities, realism and performance of
  Pearl Abyss's BlackSpace Engine, in our own way. We do not recreate its game.
- Advances come from our own experiments as well as from published work.
- Moving through a world: flying to see it, walking and riding to judge its detail.
- Worlds are large, of the order of Crimson Desert's.
- Linux first is acceptable; Windows may follow or go alongside.

## Consequences

Little is published about BlackSpace's costs: see [notes](../../reference/blackspace.md). The
mark must be turned into tests of our own before anyone can claim it is reached.
