# Lightwind Philosophy

Lightwind is a lightweight, next-generation engine built around one vision of
the 3D world. We judge it against that vision, not against other engines.

## Priorities

When principles conflict, the higher one wins:

1. **Vision**: the world feels alive.
2. **Simplicity**: find the problem, then its simplest complete solution.
3. **Performance**: work, memory and time are designed, never left to chance.
4. **Modularity**: it serves the three above.

**Performance has a hard floor.** Ranking third never permits missing a budget.
If the simple solution is over budget, it does not yet fully solve the problem.

## Principles

1. **The simplest solution that fully solves the problem.** No abstraction
   before a second real use. Over-engineering is a defect.
2. **Everything has a budget.** Every system declares its time and memory.
   Going over is a bug.
3. **Data first.** Design the memory layout before the code.
4. **Every system is replaceable, and removable without a trace.**
5. **Every feature must serve the vision.** Otherwise it is deleted. Bloat is
   bad code.
6. **Next generation, by evidence.** We pursue modern rendering, optimization
   and memory management. A technique earns its place by measurement or by what
   it makes possible. Neither novelty nor habit is a reason.
7. **Code is clean when one person can explain it.** This applies equally to
   code written by agents.

## Everything is a plugin

Every *system* is a plugin. Not every *operation* is a plugin call.

- A tiny core owns memory, scheduling, plugin lifetimes and the GPU device.
- Plugins declare what they read, what they write, and their budgets.
- Plugins never call each other. They share data through the core.
- Boundaries are coarse: cross them per system, never per element.
- Each plugin's memory and GPU resources are tracked, so unloading frees
  everything once the GPU has finished using it.
- If a data layout changes, the plugin migrates its state or rebuilds it.
- Development builds hot-swap. Release builds compile plugins together.

Inspired by [spatiotemporal composability](https://github.com/cordiverse/paper):
effects can be fully undone, and dependencies are declared.

## How we work

- The human holds the vision and judges feel.
- Agents explore and build. Prototypes are disposable.
- Measurements decide whether a technical claim is true.
- Every feature ends with an optimization run: measure, find the main cost, try to
  reduce it, and record before and after.
- Every experiment states its question and what result would kill the idea.

Only the project owner changes this file's meaning. Record each change as a
decision in the [wiki](wiki/INDEX.md).
