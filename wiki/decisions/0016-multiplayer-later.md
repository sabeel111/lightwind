---
type: decision
status: accepted
updated: 2026-12-01
related: [0012-multiplayer.md, ../gaps.md]
---
# 0016: Multiplayer is a later expansion

## Context

Work was starting to be ordered by multiplayer needs. The owner corrected that.

## Decision

Multiplayer is added later. Until then the engine only stays compatible with it. Gaps that
matter only to multiplayer do not delay other work.

## Consequences

Compatible means: simulation apart from drawing, a fixed step, plain state, identical replay on
one machine. These stay in the gate. [0012](0012-multiplayer.md) still holds.
