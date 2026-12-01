---
type: system
status: current
updated: 2026-12-01
related: [rendering.md, gate.md, ../decisions/0003-agent-first-headless.md]
---
# Commands

`lightwind run` is for agents and `./play` (`lightwind-view`) is for people. Both run the
same engine. Run `lightwind` alone for its options.

- `--game DIR`: which [game](games.md). `--scene FILE` inside it, `main.scene` by default: plain text, described in `engine/content/scene.h`.
- `--measure`: budgets become failures. Do not capture in the same run.
- `--capture N,N --out DIR`: PNG images, and `report.json` in DIR.
- Frames are shared among the scene's cameras; `--camera` picks one.
- Exit 0 only if nothing failed: budgets, validation, safety stops, GPU errors.
- The same frame on the same GPU and build gives an identical image.

- `--library FILE --script FILE` with `run`: plays the game, one tick a frame, as a text file says,
  so an agent can see what a player would. Format: `Script` in `apps/lightwind.cpp`; example:
  `games/first_light/physics.play`.
- `lightwind replay`: steps a game twice without a GPU and fails unless the states are equal.

Viewer: click to look, Esc releases the mouse, F11, Ctrl+Q quits. All other keys belong to the
game. It has no time limit and follows the display's rate.

Not built yet: the live session, `describe`, and hot swap.
