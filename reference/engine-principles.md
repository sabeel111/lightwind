# Engine principles

Searched 2026-12-01.

- Gregory, *Game Engine Architecture* [Q]: layers above hardware and OS; a gameplay
  foundation layer sits just beneath the line between engine and game.
- [Fix Your Timestep](https://gafferongames.com/post/fix_your_timestep/) [P]: the renderer
  produces time and the simulation consumes it in fixed steps. Draw an interpolation of the
  last two states. Clamp long frames, or a slow simulation spirals.
- [Acton, CppCon 2014](https://www.slideshare.net/slideshow/data-oriented-design-and-c-mike-acton-engine-director-insomniac-games/283610093)
  [Q]: if you do not understand the data, you do not understand the problem.
- Engine-building advice found [Q]: features designed without a real game rarely hold up. One
  account describes a team spending six months on rigid body stability.

Thin: nothing useful was found on job systems, asset pipelines or hot reload.
