# Very many lights with shadows (Light Budget)

Goal: scenes with hundreds of lights that cast shadows should cost a fixed, small amount per pixel,
and the lights that matter must win when the engine has to choose. Unreal calls its version of this
"MegaLights". This is our own, smaller design. It is built in steps, and each step can be switched off.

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

## Step 1: the important lights win (opt-in)

Setting `rendering/lights_and_shadows/light_budget/prioritize_lights` (default **off**, so existing projects choose lights and shadow slots exactly as Godot does; recommended on for new projects). It is independent of the `light_budget` build option.

* `LightStorage::update_light_buffers`: when more omni, spot or area lights are visible than the cluster holds, the ones with
  the highest importance stay (importance = peak energy times colour, softened by distance relative to range). A one-time
  warning tells the developer to raise the limit.
* `RendererSceneCull`: lights ask for shadow atlas slots in order of the same importance, so the slots go to the lights
  that matter most. A light that already owns a slot keeps it.

With the setting on, a scene that fits (fewer lights than the limit, enough atlas slots) still renders as before; only a scene that exceeds a limit picks different lights. With it off nothing changes.

Measured with `tests/many_lights` (100 omni lights, Forward+, lavapipe), error is the mean absolute pixel difference
to the same scene with no limit, in 8 bit:

| Case | before | after |
|---|---|---|
| cluster limit 32 for 100 lights | 15.07 | 2.88 |
| shadow atlas with room for 44 of 100 omni lights | 0.55 | 0.19 |

## Step 2: Light Budget (opt-in)

Project settings (Forward+ only):

* `rendering/lights_and_shadows/light_budget/enabled` (default **false**). Can be changed at run time with
  `ProjectSettings.set_setting`, so a game can offer it as a quality option.
* `rendering/lights_and_shadows/light_budget/samples` (1 to 7, default 4).
* Build option `scons light_budget=no` leaves the shader code out of the binary (default yes).

How it works, per pixel, in the normal forward shader (`scene_forward_clustered.glsl`):

1. Pass 1 walks the cluster's omni and spot lights and gives each a cheap weight: colour brightness times falloff
   (window and 1/d²) times spot cone times a small angle term. It keeps the 8 heaviest lights and the sum of all weights.
2. Pass 2 shades those 8 exactly. The remaining lights are sampled: `samples` points are spread evenly over their weights
   (one random offset per pixel). A light hit by a point is shaded once with the real light code (materials, projectors,
   soft shadows, transparency all work) and counted `hits * step / weight` times. This is an unbiased estimate: the
   average brightness is the same as without the budget, only noisy.

Because the real light function is used, nothing about materials changes and transparent objects work too. The weight is
only a guess used to pick lights, so it does not have to be exact: a better guess means less noise.

Materials with backlight or transmittance ignore the angle term (they light up from behind).

Measured on `tests/many_lights` (500 omni lights, range 10 m, about 43 overlap a pixel, no shadows, 4 samples), compared with
the exact result:

| | RMS error (8 bit) | brightness bias |
|---|---|---|
| 1 sample | 12.5 | -0.7 |
| 4 samples | 5.9 | -0.15 |
| 7 samples | 3.8 | -0.06 |
| 4 samples with TAA | 1.7 | |

## Step 3: screen space shadows for lights without a shadow map (opt-in with the budget)

A light that has shadows switched on but got no slot in the shadow atlas used to cast no shadow at all.
With `rendering/lights_and_shadows/light_budget/screen_space_shadows` (default true, only active when the budget is on) such a
light is shadowed by a short ray from the pixel toward the light, marched through the **depth pyramid of the last frame**
(`DepthPyramid`, farthest-depth chain, PR 345). 12 steps, spaced closer near the surface, up to 12 m, jittered per pixel
(TAA smooths it). A ray point blocks when it is behind a seen surface by 2 cm (plus 1 % of the distance) up to 0.5 m,
so the space behind a pillar does not count as inside it.

* The shader reads the new `LightData.screen_shadow` flag (1 for lights that want a shadow and have no map and no ray query).
  Lights without shadows enabled stay unshadowed.
* Only what was visible on screen in the last frame can cast these shadows. Rays that leave the screen count as lit, and fast
  moving objects lag one frame. One camera only (no XR).
* Resource use: one more texture binding (42, set 1) and 80 bytes in the implementation UBO. The pyramid is only built when asked for.

Measured (`tests/many_lights`, 60 omni lights, atlas with room for only 2 of them, 7 samples), mean absolute difference to the
same scene with a shadow map for every light:

| | error |
|---|---|
| lights without map unshadowed | 1.31 |
| screen space shadows | 0.93 |

Picture: `/mnt/project-files/many-lights/screen-space-schatten.png`.

## Denoising

No separate denoiser was written. The noise of the budget sits in the final colour (lights, materials, shadows are
added in one forward pass), so a spatial filter would also blur textures. What exists and works with it:

* TAA (RMS error 5.9 to 1.7 at 4 samples) and the upscalers FSR 3.1 and DLSS, which run on the temporal output.
* DLSS Ray Reconstruction of the NVIDIA path tracer port needs the path tracer's guide buffers (albedo, normals, motion of
  specular), so it is not usable here, and it is NVIDIA only.
* A vendor neutral denoiser that works on a separate light buffer (like SSIL does) is the next step if real GPU tests show
  too much noise with TAA on. It needs the budget to write lighting to its own texture first.

### Known limits

* Noise. Use TAA or an upscaler (FSR, DLSS) with it. Without them the pattern is static grain.
* Only omni and spot lights. Directional and area lights are shaded as before, and the 8 exact lights are always the heaviest ones.
* Mobile and Compatibility renderers ignore the setting. Vertex lighting ignores it.
* **It only pays off for large-range lights in dense scenes, and it costs for small-range lights.** The weight pass runs
  over every light in the cell (twice), so cost is not completely flat: about two cheap distance tests per light plus
  the sampling, on top of shading the 8 exact lights. Measured on real GPUs (PC test, 500 omni lights, range 7 m, no
  shadows): RTX 5090 0.43 ms with the budget off, 0.97 ms on (2.3x slower); AMD iGPU 17.6 ms off, 51.0 ms on (2.9x
  slower). With TAA, and with `prioritize_lights` on, the picture is the same. At that range only a few lights overlap
  a pixel and the plain clustered path is already cheap, so the budget loses. The win seen on the software rasteriser
  (296 ms against 473 ms, 500 lights of 25 m range, about 270 overlap a pixel) is for lights that overlap by the
  hundreds per pixel, roughly 25 m range and up with this many lights. Rule of thumb: turn it on only if a profile
  shows the light loop dominating (dozens of lights per pixel) and leave it off otherwise. It is off by default and
  with it off the image is identical to master (difference 0 on the PC). There is no automatic switch on the average
  light range yet.
* The shadow cost is a different problem: the shadow atlas decides how many lights have a shadow at all, see
  "Shadow atlas settings". The budget does not make shadow maps cheaper to render.
* A pipeline with the setting on is compiled when a material first draws with it. Switching at run time can cause a one-time hitch.

## Shadow atlas settings

Each omni light needs 2 slots, each spot light 1. Slots per quadrant: 1, 4, 16, 64, 256 or 1024
(`positional_shadow/atlas_quadrant_N_subdiv`). A slot is `atlas_size / 2 / sqrt(slots)` pixels wide, for example a
8192 atlas with 256 slots per quadrant gives 256 px maps. A good start for 500 lights: `atlas_size=8192` and all four quadrants on 256.
Lights are given slots by importance (step 1), so the nearest and brightest ones get the shadows when the atlas is too small.

## Test project

`tests/many_lights`:

```
godot --path tests/many_lights -- --lights=500 --range=10 --kind=omni --shadows=1 --budget=1 --samples=4 \
    --quads=256,256,256,256 --taa=1 --warmup=30 --frames=60 --out=result.json --shot=shot.png
```

Prints and saves average and 95th percentile CPU frame time, GPU render time, and draw calls. Options are listed in
`main.gd`. `--seq=PREFIX` saves every measured frame, to check popping and noise.

## Not done yet

* Real GPU timings for dense, large-range scenes (500 to 1000 lights of 25 m range, with and without shadows). Only the 500 lights at 7 m case has been measured on the PC (see Known limits).
* Optional: skip the budget automatically when the average light range is small.
* Ray-traced shadows for lights without a map on GPUs with ray queries (the ray tracing thread has the query path).
* A separate light buffer with a spatial and temporal denoiser, only if the GPU tests show TAA is not enough.
* Area lights and the mobile renderer.
