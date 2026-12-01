# Lightwind Wiki

The project's memory. **The tree is for finding pages; links form the graph.**
Start here and follow only what the task needs.

## Map

- [Philosophy](../PHILOSOPHY.md): priorities and rules; outranks every page here
- [Vision](vision.md): what Lightwind should feel like, and what is still open
- [Research](research.md): techniques we propose, and why
- [Reference](../reference/INDEX.md): outside sources and notes; look here before searching the web
- **[Next seven steps](plan-next.md): start here to continue the work**
- **[Gaps](gaps.md): what is missing or wrong, and when to deal with it. Read before new work**
- [Plan](plan.md): phases, agent interface and exit tests
- [Checkpoint 1: First Light](checkpoints/1-first-light.md): the first world you can open
- [Plan: jobs, then physics](plan-jobs-physics.md)
- [Plan: foundations](plan-foundations.md): positions and objects
- [Plan: engine and game separation](plan-separation.md)
- [Hardware](hardware.md): the development machine
- [Log](log.md): everything that happened, newest first

**Decisions**
- [0001 Plugin architecture](decisions/0001-plugin-architecture.md): systems are plugins; boundaries are data
- [0002 C++20](decisions/0002-cpp20.md): the engine language and why
- [0003 Agent-first and headless](decisions/0003-agent-first-headless.md): agents are the primary users
- [0004 Vulkan and Slang](decisions/0004-slang.md)
- [0005 Budget and safety](decisions/0005-budget-and-safety.md): the floor profile and its limits
- [0006 Noncommercial license](decisions/0006-license.md)
- [0007 Scale with the machine](decisions/0007-hardware-scaling.md): the floor is not a ceiling
- [0008 No outside contributions yet](decisions/0008-no-outside-contributions.md)
- [0009 Platforms](decisions/0009-platforms.md): x86-64, Linux and Windows, weak to powerful
- [0010 Engine and game are separate](decisions/0010-engine-game-separation.md): the engine knows how, the game says what
- [0011 Engine first, and the mark](decisions/0011-engine-first-ambition.md): core before game features; the BlackSpace mark
- [0012 Multiplayer](decisions/0012-multiplayer.md): 64 players, later
- [0013 Jolt](decisions/0013-jolt.md): gameplay physics
- [0014 Optimization runs](decisions/0014-optimization-run.md): every feature ends with one
- [0015 Interactable world](decisions/0015-interactable-world.md)
- [0016 Multiplayer is a later expansion](decisions/0016-multiplayer-later.md)
- [0017 What the world remembers](decisions/0017-forgetting.md)

**Systems**
- [Core](systems/core.md): arenas, handles, safety limits, platform layer
- [Physics](systems/physics.md): Jolt, what is simulated, coming loose, forgetting
- [Jobs](systems/jobs.md): one pool for every core
- [Gate](systems/gate.md): what `./check` proves, and its gaps
- [Positions and objects](systems/objects.md)
- [Games](systems/games.md): what a game is, and the interface to it
- [World generation](systems/world.md): erosion, rivers, fields
- [Engine and rendering](systems/rendering.md): plugins, GPU memory, terrain, sky
- [Commands](systems/commands.md): run, report, viewer
- [GPU device](systems/device.md): headless Vulkan device

**Experiments**
- [0001 Forest](experiments/0001-forest.md): planned; does cost follow pixels, not trees?
- [0002 Far forest](experiments/0002-far-forest.md): planned; impostors, voxels or aggregates

**Bugs**: none yet

## Page types

Create a folder when its first real page exists. No empty stubs.

| Type | Path | Contains |
|---|---|---|
| System | `systems/<name>.md` | Purpose, data layout, reads/writes, budget, measured cost, code paths |
| Decision | `decisions/NNNN-<name>.md` | Context, decision, consequences |
| Experiment | `experiments/NNNN-<name>.md` | Question, kill criterion, method, result, what we learned |
| Bug | `bugs/NNNN-<name>.md` | Symptom, cause, fix, regression check |

## Rules

1. **One fact, one home.** Link to it instead of copying it.
2. **Current pages are rewritten; history is kept.** System pages describe now.
   An accepted decision's content is not rewritten: supersede it with a new page
   and change only its status and link.
3. **Keep failures.** Dead experiments and fixed bugs stop us repeating them.
4. **Link both ways** through `related` when pages depend on each other.
5. **Be checkable.** Cite code paths. Give measurements their machine, build
   and command.
6. **Keep pages small.** One subject each; split when it stops being one.
7. **Code wins on what exists.** If a page disagrees with it, fix the page.

Every page except this index and the log starts with:

```yaml
---
type: system | decision | experiment | bug | reference
status: see below
updated: YYYY-MM-DD
related: [relative/path.md]
---
```

Status: system and reference `current | draft | removed`; decision
`proposed | accepted | superseded`; experiment `planned | running | adopted | dead`;
bug `open | fixed`.
