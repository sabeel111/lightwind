---
type: decision
status: accepted
updated: 2026-12-01
related: [0007-hardware-scaling.md, ../systems/core.md, ../systems/gate.md]
---
# 0009: Platforms

## Context

Lightwind is for modern x86 machines generally, from low-end to powerful.

## Decision

Modern x86-64 hardware, on Linux and Windows. The RTX 3050 is where the budget must be
met. Weaker machines should still work, at lower quality; stronger ones should use
what they have.

## Consequences

- Operating system code lives only in `src/core/platform_*.cpp`, and the gate checks it.
- A GPU is chosen by the features it reports, never by vendor or model.
- Features that only strong GPUs have must be optional. Mesh shaders and ray tracing
  are not reported by the integrated GPU here, so the renderer needs a path without
  them, or a decision to drop such GPUs, before phase 3.
- The gate tests every usable GPU in the machine.
- Claims about Windows need a Windows machine. Until then only compiling is checked.
