---
type: decision
status: accepted
updated: 2026-12-01
related: [../plan.md, 0002-cpp20.md]
---
# 0004: Vulkan and Slang

## Context

Plugins need to own their shader code and share common parts without copies.

## Decision

Vulkan is the graphics API. Shaders are written in Slang and compiled to SPIR-V
at build time.

## Consequences

`slangc` is a required build tool. Shader warnings fail the build.
