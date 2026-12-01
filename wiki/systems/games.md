---
type: system
status: current
updated: 2026-12-01
related: [../decisions/0010-engine-game-separation.md, ../decisions/0012-multiplayer.md, commands.md, world.md]
---
# Games

**The engine knows how; the game says what.** A game is a directory in `games/`:

| File | Says | Documented in |
|---|---|---|
| `world.txt` | size, sea, coast, ridges, hills, erosion, rivers, moisture | `engine/world/recipe.h` |
| `materials.txt` | layers of color, with rules over wetness, height, slope, rivers | `engine/content/content.cpp` |
| `objects.txt` | kinds of object, and where the land offers them (optional) | `engine/content/content.cpp` |
| `main.scene` | seed, sun and cameras, for headless runs | `engine/content/scene.h` |
| `game.cpp` | players, rules, time of day | `engine/game/game.h` |

`./play NAME` opens one. Adding a directory is enough: the build and gate find it.

## The interface (`engine/game/game.h`)

Plain C. The only engine file a game may include. A game's state is one block of bytes without
pointers, owned by the engine (`engine/game/host.h`). `step` runs at a fixed 60 Hz from the
state, up to 64 inputs, and services whose answers depend only on the world. `view` blends the
last two states for drawing and changes neither.

Changes to [objects](objects.md) are part of the simulation, beside that block.

So the state can already be copied, compared and replayed. `lightwind replay` does that with
64 players and no GPU. Networking is not built: this is the place it attaches.

Games: `first_light` (an island to fly over and walk) and `red_desert` (a glider), which
exists to prove that a different game needs no engine change.

**Parts.** `view` may also give up to 256 simple shapes, posed and colored, that the game draws
itself with (`LwPart`). Nothing collides with them. First Light's robot (`robot.h`) is 40 or so,
posed by arithmetic from how its body moves; it costs 0.02 ms of GPU time.
