---
type: decision
status: accepted
updated: 2026-12-01
related: [../plan.md, 0001-plugin-architecture.md]
---
# 0003: Agent-first and headless

## Context

Coding agents are the main drivers of the engine and of games made with it.
Humans must still be able to inspect and edit. The engine will be open sourced.

## Decision

The engine runs headless, and the agent interface comes before any human one.
It must let an agent check its work clearly. The human interface comes later.

## Consequences

- Every capability must be usable and observable without a window.
- Content that agents or humans edit has a text form.
- How a game feels is still judged by the owner; agents cannot verify it.

The proposed shape of the interface is in the [plan](../plan.md).
