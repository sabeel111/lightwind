---
type: reference
status: current
updated: 2026-12-02
related: [plan.md, gaps.md, vision.md, experiments/0001-forest.md, experiments/0002-far-forest.md]
---
# Plan: the next seven steps

The order the owner asked to be saved on 2026-12-02. **The goal: a dense, living forest that the robot
can walk and push through**, because only a real, game-like place shows how good the engine is.
It refines [the plan](plan.md), whose order it replaces until step 7 is done.

Each step gets its own plan before code, and an
[optimization run](decisions/0014-optimization-run.md) at its end. **None has begun.**

| # | Step | Why here | Done when (to be refined in its plan) |
|---|---|---|---|
| 1 | Shadows and grounding: objects and the robot cast shadows | Everything seems to float, which spoils every look from now on. Small, with a large gain | Objects and the robot sit on the ground in pictures, within budget |
| 2 | Hot swap and the live agent session | Owed since phase 1 and postponed twice. The forest needs hundreds of small experiments | The exit of phase 1 in [the plan](plan.md) passes |
| 3 | Streaming and memory cleanup | It changes how ground and objects are stored; trees first would mean doing part of them again | Worlds larger than memory, crossed without a hitch; nothing allocated outside budgets |
| 4 | Grass and trees | The near ground is bare | A robot walks through both, within budget |
| 5 | Wind | Grass, bushes and trees read one field | They move together |
| 6 | The distant forest | [Experiment 0002](experiments/0002-far-forest.md), five candidates | It has a result, at 10k, 100k and 1M trees |
| 7 | Light and air: sun through leaves, fog, clouds | Then the real question can be asked | The owner stands in it and says whether it feels alive: [0001](experiments/0001-forest.md) |

Steps 1 and 2 are proposed to be done next, together.

## Waiting for the owner

- **"Go" for steps 1 and 2.**
- **Before step 4:** the integrated Radeon reports neither mesh shaders nor ray tracing. Either
  the forest uses methods that work everywhere, with faster paths on stronger cards (proposed),
  or such GPUs are dropped. See [platforms](decisions/0009-platforms.md).

## Left until after the forest

Riding, floating objects, buildings, Windows, multiplayer. See [gaps](gaps.md).

## Where things stood when this was saved

The robot was finished and tested in part. The full gate had been stopped once by the kernel
running out of memory, and was running again. The [log](log.md) and git say how it ended: if
`main` has no commit about the robot, the work is on the branch `wip/robot`.
