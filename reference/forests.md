# Forests

## Nanite Foliage (Unreal) [P]

[Epic documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-foliage), experimental.

- **Voxels:** clusters of up to 128 bricks of 4x4x4 voxels replace triangles when
  they have lower simplification error. A normal distribution is stored per voxel
  and one normal is picked stochastically per pixel.
- **Assemblies:** parts stored once and instanced. Claimed: a tree from 3.5 GB to
  about 29 MB on disk, and about 36 MB to 2.7 MB streamed in one view. The example:
  41M triangles, 12 unique parts, 2,160 instances, 850 bones.
- **Skinning replaces vertex offset for wind.** Claimed 100,000 bones in about
  0.1 ms. Animation stops below a screen size.
- **Limits:** experimental; shadow maps need distant animation disabled; wind is
  global direction only, with no object interaction.
- 500,000+ trees at 60 fps on PS5 in the Witcher 4 demo [S].
  ([summary](https://daily.dev/posts/large-scale-animated-foliage-in-the-witcher-4-unreal-engine-5-tech-demo-unreal-fest-stockholm-2025-tnchqa4vo))

## Ghost of Yotei [P]

[PlayStation Blog](https://blog.playstation.com/?p=411201). GPU compute culls over
one million trees, rocks and bushes to about sixty thousand items. Weapon sweeps
render into a cut buffer; grass deforms with wind and bodies.

## Path traced foliage, NVIDIA 2026 [P]

[doi 10.1145/3820021](https://doi.org/10.1145/3820021). 60M plants, 230 models, 25 km2.
RTX 4090, 1440p upscaled to 4K, 1 sample per pixel, two bounces, 60 fps.

- **Bones merge with distance** under an error bound, and the simplified skeleton is
  fitted to match the **mean and variance of the original's motion**. Coefficients
  crossfade between LODs. All from one stateless wind field.
- **Leaf-preserving simplification:** record the error at which each feature would
  collapse, then stop short of it. Plain quadric simplification thins foliage.
- **Opacity micromaps** replace fine detail with three crossed proxies per chunk,
  holding baked normals and material references. Dithering must conserve area:
  without it coverage is 11% too high and the tree darkens. Grazing bias needs a
  normal correction.
- **Last LOD:** the whole plant as three crossed proxies. **Beyond an animation cutoff
  plants are static.** Low plants are stamped into terrain as XOR delta maps; far
  trees merge into one aggregate per group.
- LOD distance grows where wind exceeds the nominal strength, such as under a helicopter.
- 3M instances live, against nearly 4 billion at full detail. Memory rises mostly in
  the first 1 km. About 6 GB for textures, denoiser and framebuffers is extra.
- **Limits:** no translucent foliage; rigid pieces only, so not for close-up; distant
  LODs keep too much detail and **rely on a temporal denoiser** to hide noise and switches.
- It found voxel bricks about 4x slower **to ray trace**. That does not apply to raster.

## Tetrahedral cages, AMD 2026 [P]

[doi 10.1145/3820014](https://doi.org/10.1145/3820014). RX 9070 XT, 1080p, two rays per pixel.

- Cages move; meshes and their BVHs stay static. 584M triangles, 2.8M tetrahedra:
  12.43 ms and 770 MB. **Updating costs 9.66 ms of it (78%)**; tracing 2.42 ms.
- Runs through instance transforms, so it needs no special hardware feature.
- Slight overlap hides cracks; the watertight version is 19-80x slower.
- Clipping adds 1.3-2.3x triangles. Not for topology changes such as destruction.
- Press gave other figures (25,000 plants, 80 to 1.7 GB), which we did not find in the
  paper. Use these.

## Procedural trees, HPG 2025 [P]

Real-Time GPU Tree Generation. RX 7900 XTX, 1080p, 1,200 trees and bushes of 20 types.

- 3.13 ms to the G-buffer, 4.72 ms with shadows. Continuous LOD: 3.6M triangles to 8.7k.
- **The 51 KiB headline leaves out 1.5 GiB of work graph backing memory**, though it can
  be reused outside the graph. It varied a lot across GPUs and drivers.
- 704 bytes per species, from an extended Weber-Penn model. Wind rotates each stem
  segment, giving 16.5k implicit bones for one tree without storing any.
- Seasons, snow, blossom and leaf fall from one parameter.
- Distance: merge leaf lobes, shrink leaves away and enlarge the rest, skip thin stems.
- D3D12 work graphs. The tree model does not depend on them.

## Far-field appearance

- **Scene aggregation, 2025** [P],
  [doi 10.1145/3708343](https://doi.org/10.1145/3708343): volumes of SGGX lobes plus
  precomputed visibility. Its forest (175M triangles after instancing) takes **1.06 GB and
  16,064 s to precompute**. CPU renderer. Direct light only, no leaf transmission, and
  no animation is shown. Independent voxels double-count flat surfaces and make a
  checkerboard; a fitted ellipsoid per voxel reduces it. One NDF lobe was enough for the
  diffuse oleander, with no visible loss over four.
- [SGGX, 2015](https://research.nvidia.com/sites/default/files/pubs/2015-08_The-SGGX-microflake/sggx.pdf)
  [Q]: anisotropic volumes that filter well; shows a voxelized forest.
- [Fast voxelization and LoD, 2026](https://arxiv.org/abs/2604.13191) [A]: up to
  three SGGX distributions per block at 6 bytes each. Offline renderer.

## Overdraw [S]

[Cinevva](https://app.cinevva.com/blog/2026-05-11-foliage-overdraw): claims 8-15x
naive overdraw, 1-2x with a full set of techniques. No measurements or hardware
given, so use it only as a list of ideas.
