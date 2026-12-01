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

## Ray traced foliage [S]

[Jon Peddie, October 2026](https://www.jonpeddie.com/news/amd-nvidia-rework-foliage-rendering/)

- **AMD, tetrahedral cages:** the cage moves and the mesh and its BVH stay static.
  About 25,000 plants and 500M triangles, primary and shadow rays, over 60 fps at
  1080p on an RX 9070 XT. BVH 80 GB to 1.7 GB; update 300 to 3.3 ms.
- **NVIDIA:** 60M animated plants over 25 km2, path traced at 60 fps at 1440p on an
  RTX 4090, upscaled to 4K. Merged bones for LOD, leaf-preserving simplification,
  opacity micromaps where cheaper, instance partitions. Distant LODs add noise.
- doi 10.1145/3820021 groups distant plants by projected size, stamps low plants
  into terrain, and merges the farthest into one aggregate [Q]. It is probably the
  NVIDIA work, but that link is an inference.

## Procedural trees [Q]

[Real-Time GPU Tree Generation, HPG 2025](https://diglib.eg.org/items/93fc78c0-71fa-4511-8564-a7e5268bf27a):
geometry generated every frame from kilobytes of code; 3.13 ms on an RX 7900 XTX;
34.8 GiB if stored as plain meshes. Needs D3D12 work graphs with mesh nodes.

## Far-field appearance

- [SGGX, 2015](https://research.nvidia.com/sites/default/files/pubs/2015-08_The-SGGX-microflake/sggx.pdf)
  [Q]: anisotropic volumes that filter well; shows a voxelized forest.
- [Scene aggregation](https://arxiv.org/html/2409.03761v1) [Q]: SGGX mixtures,
  including a forest.
- [Fast voxelization and LoD, 2026](https://arxiv.org/abs/2604.13191) [A]: up to
  three SGGX distributions per block at 6 bytes each. Offline renderer.

## Overdraw [S]

[Cinevva](https://app.cinevva.com/blog/2026-05-11-foliage-overdraw): claims 8-15x
naive overdraw, 1-2x with a full set of techniques. No measurements or hardware
given, so use it only as a list of ideas.
