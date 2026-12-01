# BlackSpace Engine (Crimson Desert)

Inspiration for quality, not something to recreate. No primary talk, slides,
frame timings or memory figures were found. A closed-door GDC 2025 showing
exists [Q]. Treat everything here as reported.

## Reported from the G-CON talk, November 2026 [S]

[OtakuKart](https://otakukart.com/pearl-abyss-says-crimson-deserts-blackspace-engine-can-render-500000-trees-in-a-single-scene-across-its-200-square-kilometer-open-world/),
[HappyGamer](https://happygamer.com/crimson-desert-blackspace-engine-500000-trees-180184/)

- Up to 500,000 trees in one scene, in a world of about 200 km2.
- Five LOD levels. Impostors for more than 100 tree species, chosen by position
  and view direction.
- Handmade sample regions, whose rules for density, slope, erosion and landmarks
  were extended across the map with Houdini.
- More than 20,000 independently managed units, loaded by location and direction
  of travel.
- Wind affects vegetation, fog and dust. Rain changes wet reflections, and snow
  changes brightness and visibility. Grass bends underfoot; attacks cut plants.
- "Our goal was not the most realistic forest. It was the most readable forest."

## Reported elsewhere

- Per-pixel ray traced diffuse GI, hybrid screen-space and ray traced reflections,
  from coverage of a Digital Foundry analysis. Native 4K at 60 fps on a
  Radeon RX 7900 XTX [Q].
  ([Digital Trends](https://www.digitaltrends.com/gaming/crimson-desert-delivers-native-4k-ray-tracing-without-upscaling/))
- FFT ocean and shallow water simulation [Q].
- Froxel ray marching for fog, smoke and clouds; full path tracing with no baked
  lightmaps [S], from a pre-release article that says this may change.
  ([GameGPU](https://en.gamegpu.com/test-gpu/action-fps-tps/trassirovka-puti-v-crimson-desert-tekhnicheskij-razbor-blackspace-engine))
- Image noise in dim interiors and shadow is the commonest visual complaint [Q].

## Conflicts and unknowns

- Impostors: OtakuKart reports them; another outlet claims the engine avoids them [Q].
  The better attributed report is the first.
- Full path tracing versus hybrid: unresolved.
- What each LOD does, and all costs: unknown.
