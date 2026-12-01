---
type: reference
status: draft
updated: 2026-12-01
related: [decisions/0001-plugin-architecture.md, experiments/0001-forest.md, plan.md]
---
# Vision

## Confirmed by the owner

- The world should feel alive. Crimson Desert inspired this quality; we do not
  recreate that game.
- Lightweight, highly optimized and next generation, without bloat.
- An engine for creating open-world games.
- **First focus: a living natural world.** Wind, light and other natural
  elements, terrain, trees, and the textures of objects.
- **One of the biggest goals: real-life terrain and natural biomes at minimal
  cost.** Large dense forests, deserts and grasslands, with different species of
  grass and trees. Rendering a large forest is a key emphasis.
- **Not everything comes at first.** Destruction is last and can be ignored for now.
- Also in scope, order not set: physics, object interaction, buildings that can
  be entered, and creating things in the world.
- **Water must look very good at little compute cost**, and terrain must look real:
  rivers that carve the land and form natural banks.
- Modern x86 on Linux and Windows, scaling from weak to powerful machines.
  See [0009](decisions/0009-platforms.md).
- The core comes first; game level design comes later.
- High fidelity and high performance together; neither is traded away silently.
- Memory comes first: RAM layout, and how data moves between CPU and GPU.
- **First experiment:** [one dense forest](experiments/0001-forest.md). The RTX 3050 is
  the minimum hardware, a floor and not a target. Stronger machines run it better.
  See [0007](decisions/0007-hardware-scaling.md).
- **AI coding agents are the primary users**, and the engine runs headless. Humans
  stay in the loop and get an interface later.
  See [0003](decisions/0003-agent-first-headless.md).
- The engine is for our own games first, then for a vibrant community to build with.
  The license is noncommercial for now. See [0006](decisions/0006-license.md).
- The engine is written in C++20. See [0002](decisions/0002-cpp20.md).
- The engine expresses the owner's own way of viewing the 3D world.
- Agents let us prototype and experiment faster.

## Proposed, not decided

- **Shared fields.** Wind, light, moisture and heat are shared data that systems
  read and write, so the world reacts coherently.
- **Cost follows visible pixels, not trees.** Species are compact recipes;
  trees share parts; detail becomes an aggregate with distance.
- **The world is generated from fields.** Height, moisture, temperature, soil and
  slope decide which biome and species grow where.
- **Memory rules.** Reserve up front; group by lifetime; handles in shared data;
  send changes only; no waiting on GPU readback in the frame loop.

## Open

- What does the owner see in a 3D world that others miss?
- What happens in the first ten seconds that makes it feel alive?
- "Creating stuff": does the player build in the world, or only the author?
- How large is the world?
- Visual target: photoreal, or a stylized reality?
- What is the system RAM budget?
