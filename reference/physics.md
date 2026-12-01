# Physics

Searched 2026-12-01.

| | [Jolt](https://github.com/jrouwe/JoltPhysics) | [Box3D](https://box2d.org/posts/2026/06/announcing-box3d/) |
|---|---|---|
| Maturity | 5.x; README: used by Horizon Forbidden West and Death Stranding 2 [P] | 0.1.0; its author calls it alpha [P] |
| Language | C++17 [P] | C17 [P] |
| License | MIT [P] | not checked |
| Determinism | yes; release notes for 5.7.0 say always [P] | cross-platform, conditions not given [P] |
| Large worlds | optional doubles; floats good to about 5 km from the origin [A] | doubles for position; advises under about 12 km, 24 with care [P] |
| Heightfield | yes, static [A] | yes [P] |
| Background loading | bodies prepared on a background thread [P] | not stated |
| Characters | two kinds [P] | improvements planned [P] |
| Vehicles | wheels, tracks, motorcycles [P] | a wheel joint |
| Buoyancy | rigid bodies [P] | not mentioned |
| Soft bodies | yes, in development [P] | not mentioned |
| Fracture | none; constraints can break [A] | not mentioned |
| Allocator and jobs | supplied by the application [A] | threading hooks [P] |

The cost of doubles in Jolt is unresolved: a machine summary gives both 5-10% and more than
2x. Jolt 5.6.0 notes claim up to 40% faster and 70% less memory, scene dependent.
The [Horizon talk](https://gdcvault.com/play/1027560/Architecting-Jolt-Physics-for-Horizon)
[Q] reports doubled simulation rate for less CPU time; its slides could not be read.
No independent comparison of the two was found.
