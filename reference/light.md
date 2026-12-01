# Light

## Global illumination

- [Split Radiance Cascades](https://arxiv.org/abs/2607.20384) [A]: diffuse GI from
  a sparse hash map of world-space probes, traced from visible surfaces. Costs unread.
- Ghost of Yotei [P]: baked lighting plus short-range ray traced GI.
  ([source](https://blog.playstation.com/?p=411201))
- Assassin's Creed Shadows [A]: ray traced GI for an open world. Hard cases named:
  translucent geometry, thin walls, small windows and dense vegetation.
- idTech 8 [A]: real-time GI at 60 Hz or more on all platforms.
- Frostbite surfel GI [A]: shipped at 60 fps on consoles.

Talks: [2025](https://advances.realtimerendering.com/s2025/index.html),
[2024](https://advances.realtimerendering.com/s2024/index.html).
No low-end GPU comparison of these was found.

## Shadows [Q]

[Epic on Fortnite](https://www.unrealengine.com/tech-blog/virtual-shadow-maps-in-fortnite-battle-royale-chapter-4):
animated trees and a moving sun defeat shadow caching. Reprojecting to a base pose
failed for trees because of holes. They mention distance-field shadows and a far cascade.

## Sky, fog and clouds

- [Hillaire 2020](https://diglib.eg.org/handle/10.1111/cgf14050) [Q]: scalable sky
  with no high-dimensional tables and approximate multiple scattering.
- Ghost of Yotei [P]: a light-space cloud shadow map and 16-bit float fog volumes.
- Glacier's Smolder [A]: one volumetric effects system, lit by every light system.
