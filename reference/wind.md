# Wind

- **Ghost of Tsushima** [P]: one wind direction, its magnitude varied by moving
  Perlin noise, so gusts visibly roll through grass. Particles add curl noise.
  Vorticles are invisible particles in one global array, summed by brute force;
  hundreds of them on PS4. "We're not doing any real modeling of fluid dynamics."
  ([source](https://www.gamedeveloper.com/design/using-vorticles-to-simulate-wind-in-i-ghost-of-tsushima-i-))
- **God of War** [Q]: a full 3D GPU fluid simulation, with wind motors and receivers.
  ([Renard](https://gdcvault.com/play/1025972/Wind-Simulation-in-God-of),
  [Feeley](https://80.lv/articles/santa-monica-studio-showed-how-interactive-wind-and-vegetation-were-made-for-god-of-war))
- **Assassin's Creed Shadows** [P, no numbers]: rain, wind, precipitation and clouds
  share one weather system and affect each other.
  ([Ubisoft](https://www.ubisoft.com/en-us/game/assassins-creed/news/3aw71nNlR7kZJzoCATuNtm/inside-anvil-the-technology-powering-assassins-creed-shadows))
- [GPU Gems 3, chapter 6](https://developer.nvidia.com/gpugems/gpugems3/part-i-geometry/chapter-6-gpu-generated-procedural-wind-animations-trees)
  [Q]: wind as a 2D field over terrain, with small local grids.
- [Responsive grass](https://www.cg.tuwien.ac.at/research/publications/2017/JAHRMANN-2017-RRTG/JAHRMANN-2017-RRTG-draft.pdf)
  [Q]: a physical model per blade.
