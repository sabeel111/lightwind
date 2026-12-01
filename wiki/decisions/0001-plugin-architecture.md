---
type: decision
status: accepted
updated: 2026-12-01
related: [../vision.md, 0003-agent-first-headless.md]
---
# 0001: Plugin architecture

## Context

Any part of the engine should be replaceable at any time, without modularity
costing simplicity or performance.

## Decision

Every system is a plugin around a tiny core, with coarse boundaries made of
data. The rules live in [PHILOSOPHY.md](../../PHILOSOPHY.md#everything-is-a-plugin).

## Consequences

- Competing versions of a system can be swapped and compared live.
- The core can derive the schedule from declared reads and writes.
- Shared data layouts become the real contract and need the most care.
- Unloading must wait for the GPU, and layout changes must migrate or rebuild.
- Fine-grained plugin calls are not allowed.

Not yet validated by an experiment. Swap time and release overhead are unmeasured.
