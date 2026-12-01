---
type: decision
status: accepted
updated: 2026-12-01
related: [../plan-foundations.md]
---
# 0014: Every feature gets an optimization run

## Context

The owner wants optimization at every step, not at the end.

## Decision

A feature is finished only after it has been measured, its main cost found, and an attempt
made to reduce it. Before and after are recorded, including attempts that did not help.

## Consequences

Benchmarks live in the repository and run with a command.
