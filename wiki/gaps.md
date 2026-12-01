---
type: reference
status: current
updated: 2026-12-01
related: [plan.md, plan-jobs-physics.md, decisions/0016-multiplayer-later.md]
---
# Gaps

What we know is missing or wrong, and when to deal with it. **Read this before starting a new
piece of work.** Add to it when one is found; when one is closed, move it to the end with a
link. Pages of systems hold the details; this page holds the order.

## During Jolt

| Gap | Why then |
|---|---|
| Touched objects are kept for ever, 65,536 at most; when full, nothing more can be moved | Physics touches thousands. Needs a rule for forgetting, and for being full |
| `gather_loose` walks every touched object each frame | Same |
| Objects have no owner: two players can hold one | Carrying becomes a joint, which needs a holder. Only the single-player shape is needed now |
| Anything can be lifted, whatever its mass | Strength comes with joints |
| Reach and size are spheres, even for logs and slabs | Physics brings real shapes |
| Objects do not fall, collide or block; players are not bodies | It is what Jolt is for |
| Positions and physics: local origins or doubles | The experiment that begins Jolt |

## After Jolt, before the forest

| Gap | Why then |
|---|---|
| No streaming: a world is 4096 x 4096 texels, all loaded | A map like Crimson Desert's would lose detail |
| No hot swap and no live agent session | Owed since phase 1. Agents are the primary users; postponed twice |
| Plugins and apps allocate with `new`, outside arenas and the RAM budget | Breaks our own rule |
| Undeclared access by a plugin is not stopped; resource ids are visible to all | Same |
| No upload ring, and one GPU allocation for each resource | Streaming will need them |
| Objects cast no shadows | They appear to float |

## When Windows becomes a target

- It compiles, and has never run. No CPU temperature there.

## When multiplayer begins

- **Unproven: that two machines generate the same world and object ids.** Only one compiler
  and machine were tested; rounding and the math library may differ. A first test is a second
  compiler. Saves moved between machines have the same problem.
- Changing generation changes which object an id means, and breaks saves.
- Ownership of objects between players. Sending changes. Nothing of networking exists.
- Games are trusted native code.

## Part of development

| Gap | Note |
|---|---|
| Near ground is soft; river banks step at 4 m | Forest and material work |
| Shade uses constants tuned by eye | Lighting work |
| Land past the edge of a sealess world smears | Looks bad, breaks nothing |
| Heightfields only: no caves or overhangs; buildings would be objects | Decide before buildings |
| Always Earth's sky; water look and noise fixed in the engine | When a game needs otherwise |
| Integrated Radeon: p99 over 16.6 ms | Below the floor |
| World generation mostly on one thread: 14 s | Once for each world |
| The simulation runs on one thread | Under 0.3 ms a tick for 64 players today |
| Waiting for jobs spins; untested above 12 threads | Needs other hardware |
| Unloaded cells are generated at once when looked at | Rare so far |
| Cache holds about 2 million objects; denser worlds keep reloading | Found at 8 times the density |
| VRAM of drivers is not counted; integrated GPUs count RAM twice | |
| No image is compared to a reference; mesh cracks are excluded by arithmetic only | |
| Input, picking up and resizing have no automated test | |
| No CI: the gate runs on one machine. Leak detection is off | Before contributors |
| The boundary check works by names and includes | |
| Shader formatting is unchecked; `probe` does not escape names | |

## Open questions for the owner

Those in [vision](vision.md), and: should a change ever be forgotten while a player could notice?

## Closed

- Loading on the main thread, and the 40 ms spike: [jobs](plan-jobs-physics.md).
- Game content in engine code: [separation](plan-separation.md).
