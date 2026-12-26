# Very many lights with shadows (Light Budget)

Goal: scenes with hundreds of lights that cast shadows should stay cheap, and the lights that matter must win when the
engine has to choose. Unreal calls its version of this "MegaLights". This is our own, smaller design, built in steps.
This page covers the measurement project and step 1. Step 2 (Light Budget, a bounded cost per pixel) follows in its own PR.

## What Forward+ did before

* All lights of a viewport go into a cluster grid (`rendering/limits/cluster_builder/max_clustered_elements`, default 512).
  Every pixel then loops over *all* lights of its cluster cell. Cost per pixel grows with the number of overlapping lights,
  and every light does its own shadow filtering.
* When more lights were visible than the limit, the lights that came first in culling order stayed. The others were not
  drawn at all. That order is random, so lamps appeared and vanished for no visible reason.
* The positional shadow atlas has a fixed number of slots (`atlas_quadrant_N_subdiv`). Lights asked for a slot in culling
  order. When the atlas was full, the later lights got no shadow, again at random.
* Shadow maps are already kept while nothing moves (a light re-renders its map only when it or a caster in its range changed),
  and at most 512 maps are redrawn per frame. That part needed no work.

## Step 1: the important lights win (always on)

* `LightStorage::update_light_buffers`: when more omni, spot or area lights are visible than the cluster holds, the ones with
  the highest importance stay (importance = peak energy times colour, softened by distance relative to range). A one-time
  warning tells the developer to raise the limit.
* `RendererSceneCull`: lights ask for shadow atlas slots in order of the same importance, so the slots go to the lights
  that matter most. A light that already owns a slot keeps it.

No setting is needed and a scene that fits (fewer lights than the limit, enough atlas slots) renders as before.

Measured with `tests/many_lights` (100 omni lights, Forward+, lavapipe), error is the mean absolute pixel difference
to the same scene with no limit, in 8 bit:

| Case | before | after |
|---|---|---|
| cluster limit 32 for 100 lights | 15.07 | 2.88 |
| shadow atlas with room for 44 of 100 omni lights | 0.55 | 0.19 |

## Shadow atlas settings

Each omni light needs 2 slots, each spot light 1. Slots per quadrant: 1, 4, 16, 64, 256 or 1024
(`positional_shadow/atlas_quadrant_N_subdiv`). A slot is `atlas_size / 2 / sqrt(slots)` pixels wide, for example a
8192 atlas with 256 slots per quadrant gives 256 px maps. A good start for 500 lights: `atlas_size=8192` and all four quadrants on 256.
Lights are given slots by importance (step 1), so the nearest and brightest ones get the shadows when the atlas is too small.

## Test project

`tests/many_lights`:

```
godot --path tests/many_lights -- --lights=500 --range=10 --kind=omni --shadows=1 \
    --quads=256,256,256,256 --taa=1 --warmup=30 --frames=60 --out=result.json --shot=shot.png
```

Prints and saves average and 95th percentile CPU frame time, GPU render time, and draw calls. Options are listed in
`main.gd` (the `--budget` and `--samples` options need the Light Budget, which is not part of this step). `--seq=PREFIX` saves every measured frame, to check popping and noise.

## Not done yet

* Real GPU timings (10, 100, 500, 1000 lights, with and without shadows) on the PC.
* Light Budget (step 2), screen-space or ray-traced shadows for lights without a shadow map, a denoiser.
