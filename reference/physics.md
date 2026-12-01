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

**Measured by us [M]: doubles cost about 2%** (1,000 hulls, Jolt 5.7.0). A machine summary had
given both 5-10% and more than 2x. It also said cross-platform determinism had stopped being an
option in 5.7.0; the option is still there. Jolt 5.6.0 notes claim up to 40% faster and 70% less memory, scene dependent.
The [Horizon talk](https://gdcvault.com/play/1027560/Architecting-Jolt-Physics-for-Horizon)
[Q] reports doubled simulation rate for less CPU time; its slides could not be read.
No independent comparison of the two was found.

## Other options, searched later the same day

- **AVBD**, [paper](https://graphics.cs.utah.edu/research/projects/avbd/Augmented_VBD-SIGGRAPH25.pdf)
  (Giles, Diaz, Yuksel, SIGGRAPH 2025) [Q]: a solver suited to GPUs that handles hard
  constraints. A WebGPU port reports hundreds of thousands of bodies; another lists missing
  continuous collision, sleeping and cross-device determinism. Paper not read.
- PhysX, Havok, Rapier [Q]: only listicles were found. No trustworthy benchmark.

## Networking and large worlds

- [Fiedler](https://gafferongames.com/post/introduction_to_networked_physics) [Q]: lockstep
  suits 2 to 4 players and needs determinism. Snapshots cost bandwidth and delay. State
  synchronization sends input and state, and does not need perfect determinism.
- [Godot documentation](https://docs.godotengine.org/en/stable/tutorials/physics/large_world_coordinates.html)
  [Q]: doubles cost speed and memory; shifting the origin complicates multiplayer.
- [Unreal](https://dev.epicgames.com/documentation/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5)
  [Q]: pairs of floats on the GPU, and camera-relative positions.
