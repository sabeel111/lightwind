# Terrain and ecosystems

- [Concurrent binary trees](https://arxiv.org/abs/2407.02215) [A]: adaptive
  triangulation entirely on the GPU, under 0.2 ms on console-level hardware. A
  machine summary gives about 0.1 ms update and 1.7 to 1.9 ms rendering on an
  RX 6800 XT, with a 7 MiB pool. Planetary scale needs double precision.
- Ghost of Yotei [P]: tessellation with a runtime displacement buffer for snow,
  and baked distant mountains. ([source](https://blog.playstation.com/?p=411201))
- Ghost of Tsushima [P]: paged heightmap tiles in a hierarchy.
  ([source](https://www.gamedeveloper.com/design/using-vorticles-to-simulate-wind-in-i-ghost-of-tsushima-i-))
- Virtual texturing and geometry clipmaps remain the common base [Q].
- [Landscapes combining ecosystem and erosion](https://dl.acm.org/doi/10.1145/3072959.3073667),
  2017 [Q]: vegetation and erosion affect each other in both directions.
- [Guided ecological simulation](https://reality.cs.ucl.ac.uk/projects/landscapes/bradbury15guided-lowres.pdf),
  2015 [Q]: an artist steers the simulation.
- [Navigable forests, open-source tool](https://arxiv.org/abs/2208.01471) [Q].

Thin area: we found no detailed 2025-2026 production talk on open-world terrain.
