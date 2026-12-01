---
type: system
status: current
updated: 2026-12-01
related: [rendering.md, gate.md, ../decisions/0003-agent-first-headless.md]
---
# Commands

`lightwind run` is for agents and `./play` (`lightwind-view`) is for people. Both run the
same engine. Run `lightwind` alone for its options.

- `--scene FILE`: plain text, described in `src/engine/scene.h`.
- `--measure`: budgets become failures. Do not capture in the same run.
- `--capture N,N --out DIR`: PNG images, and `report.json` in DIR.
- Frames are shared among the scene's cameras; `--camera` picks one.
- Exit 0 only if nothing failed: budgets, validation, safety stops, GPU errors.
- The same frame on the same GPU and build gives an identical image.

Viewer: click to look, WASD, Space and Ctrl, Shift, wheel for speed, G walk or fly, [ and ]
move the sun, T lets time pass, F11, Esc. It has no time limit and follows the display's rate.

Not built yet: the live session, `describe`, and hot swap.
