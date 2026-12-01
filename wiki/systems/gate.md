---
type: system
status: current
updated: 2026-12-01
related: [../plan.md, ../decisions/0002-cpp20.md]
---
# Gate

`./check` decides whether a change is finished. It unsets the display variables,
so everything it runs must work headless.

## What it checks

- Local wiki links resolve, and C++ formatting matches `.clang-format`.
- Four clang builds with warnings as errors: dev, asan (with undefined behavior),
  tsan, and release (with LTO).
- `tests/test_gpu.cpp` runs a Slang shader and verifies every value. It runs in
  dev, asan and release with Vulkan validation, which counts as a failure if missing.
- Each bug in `tests/planted/` is caught for its expected reason.

## Needs

clang, cmake, ninja, clang-format, slangc, Vulkan headers, loader and validation
layers, and a Vulkan 1.3 GPU.

## Known gaps

- Leak detection is off, because GPU drivers report leaks of their own.
- TSan covers only its planted race until we have threaded code.
- Slang files are not format-checked. There is no CI yet.

## Measured

Clean run: 23.7 s wall, on the [development machine](../hardware.md).
