# Compatibility renderer: HDR look

Project setting `rendering/gl_compatibility/hdr_look` (bool, default `false`, restart needed).
New projects that use the Compatibility renderer get it set to `true` by the project manager; existing
projects keep the old look until the setting is turned on.

## Why

Two things made the Compatibility renderer (the web and low-end path) look flatter than Forward+ and
three.js with the same scene:

1. **Sky light clipped at 1.0.** The sky radiance cubemap was `GL_RGB10_A2` and held sRGB-encoded values, so a
   sky, a sun disc or an HDR sky shader above 1.0 was cut off before it lit and reflected on objects. Studio
   reflections were dull and a bright sky could never light a scene more than a white one.
2. **Glow hugged the object.** The glow chain had four levels (`/2` to `/16`), the upsample pass overwrote each
   level so only the widest blur survived, the Environment glow level weights were ignored, and the glow
   was composited from level 0 only. Forward+ uses seven levels with weights and a soft, far reaching halo.

## What the setting changes

| | Off (default for existing projects) | On |
| --- | --- | --- |
| Sky radiance cube | RGB10_A2, sRGB encoded, clipped at 1.0 | R11F_G11F_B10F, linear, no upper limit (needs `EXT_color_buffer_float`, otherwise as "off") |
| Glow levels | 4 (`/2 /4 /8 /16`), only widest survives | 7 (`/2` to `/128`), each scaled by its Environment glow level weight and added up like Forward+ |
| Composite | `glow_buffers[0]` | the summed result of all levels |
| Glow threshold | compared with the sRGB encoded value (a linear highlight of 4.0 counts as about 2.2) | compared with linear brightness, like Forward+ |
| Glow maths | the chain averages sRGB encoded values, so a small bright spot loses most of its energy in the wide levels (about 30 times less at 80 px) | each sample is converted to linear light first, every level is blurred with Forward+'s 5 tap gaussian (two linear filtered reads per direction), the sum is added to the linear colour before tonemapping |
| Glow textures | the scene format (10 bit, scaled by 0.25 unless `use_hdr_2d`) | `R11F_G11F_B10F` (32 bit, same memory) when the GPU can render to floats, so the faint tails of the wide levels survive and the 10 bit headroom of 4.0 no longer caps bright spots; the luminance cap is Forward+'s 12 |
| Clearcoat | direct lights only | also reflects the sky like Forward+ (the coat takes its Fresnel share of the reflection, the layer below gets the rest), the base layer's `f0` is recomputed for the IOR 1.5 coating, and the direct specular `f90` has the metallic floor Forward+ uses (a car paint no longer shows a white blob where a light hits) |

The scene shader gets a specialisation constant `RADIANCE_IS_LINEAR`; reflections, ambient light and
the sky cubemap filter skip the sRGB conversion when it is set. A second one, `CLEARCOAT_IBL`, switches on the clearcoat
changes of the table. Nothing else in the lit path changes.

Measured with a bright square on black (display value at a distance, hdr_look on, `use_hdr_2d`, intensity 0.2, threshold 1.0, brightness 3 / 30):
Forward+ 245 / 255 at 40 px, 123 / 142 at 80 px, 60 / 70 at 160 px, 16 / 20 at 400 px; Compatibility 254 / 255, 128 / 133, 63 / 66, 16 / 17.
Before the change Compatibility gave 86, 38, 14, 0 for both brightness values.

Not done: Forward+ multiplies the glow input by the tonemap exposure before the threshold; Compatibility does not (about 10 % at exposure 1.1).
Forward+ also squeezes very bright samples before it averages them (the first pass of its glow); Compatibility averages first and caps afterwards, so a spot that is only a few pixels wide and hotter than about 10 glows up to 15 % weaker in the far tails.
Compatibility does not convert some colours the way Forward+ does, and nothing in the engine changes that (existing projects depend on it):
the `COLOR` of a sky shader, the `ALBEDO` and `EMISSION` of a spatial shader and the colour of a MultiMesh instance are read as sRGB values; the energy of an emissive material is multiplied in sRGB, so an energy of 4 gives about 25 times the light instead of 4 and shifts the hue; blended particles are added in sRGB space.
Stage Kit works around each of them (`OUTPUT_IS_SRGB` branch in a shader, the sRGB value of the wanted linear light for emission and instance colours, per point overlap count for the point cloud, see `stage.gd` and `shaders/`).

## Cost

Measured nowhere yet (this was developed on a CPU rasteriser; real timings come from the PC). By
construction:

* **GPU time, glow** (only with glow enabled): the old chain was 4 downsample + 3 upsample passes at
  shrinking sizes. The new chain is 7 downsample passes plus, for each of levels 0 to 5, one weighted copy and one
  additive upsample, plus a two pass blur (horizontal, vertical, 5 filtered reads each) on each of the 7 levels. That is about
  one extra half resolution pass (level 0 copy), one half resolution blur pair, and tiny passes for the smaller levels
  (the blur of level 0 is the largest, about four times the cost of the old level 0 downsample). The filter pass decodes
  sRGB in 5 taps (a `pow` each). Expect below 0.5 ms at 1080p on a mid-range GPU; to be measured.
* **GPU time, sky**: the same number of cubemap passes as before; one texture format changed. No cost per frame
  unless the sky is re-rendered (realtime sky or changed sky shader).
* **Memory, sky**: R11F_G11F_B10F is 32 bits per texel, exactly as RGB10_A2, so the radiance cubemaps do not
  grow (RGBA16F would double them; it is not used).
* **Memory, glow** (only with glow enabled): result textures for all 7 levels (the blur needs a temporary texture), about 1.33x the size of
  level 0 on top of the level textures (about 2.8 MB at 1080p, each at 32 bit now, `use_hdr_2d` no longer doubles it), plus about 1.3 % for the three extra levels.
* **Fallback**: without `EXT_color_buffer_float` (some old mobile GPUs, rare on WebGL2) the sky stays RGB10_A2 and
  only the wide glow is used. With the setting off nothing changes at all, including memory.

## More things `hdr_look` changes

- **Shadowed lights are summed in linear space.** Additive light passes (the spot and omni lights with shadows) were
  added to the sRGB-encoded scene buffer, which made the lit surface about 1.7 times too bright once glow is on. With
  `hdr_look` the first shadowed light is summed linearly (it switches on `linear_shadowed_light_sum`, see
  `COMPAT_LIGHT_SUM.md`).
- **Aerial perspective of the fog** (`fog_aerial_perspective`) is evaluated like in Forward+: the fog takes the colour of
  the sky radiance cubemap in the viewing direction. Without `hdr_look` the setting still has no effect.
- **Sky shaders must write sRGB.** The engine decodes the `COLOR` of a sky shader with `srgb_to_linear` in every pass,
  also the pass that fills the radiance cubemap, so a sky shader that writes linear values makes reflections and
  ambient light far too dark (a metal floor reflected black, water had no sky in it). Encode the colour at the end of
  `sky()` when running in Compatibility (Stage Kit's `stage_sky_day` and `stage_sky_studio` have an `encode_srgb` uniform).

## Cost of the wide glow

Passes per frame with seven levels: filter (half resolution, 5 reads), 6 downsamples, 12 blur passes (5 reads each, levels 1 to 6),
6 combine passes (weighted level plus the 8 read upsample of the next smaller result). Savings that leave the picture the same:

- The filter pass decodes its five reads with the polynomial of the scene shaders instead of `pow()` (15 `pow()` per pixel of a
  half resolution frame). The glow of values above 1.0 is up to a few percent stronger than with the exact curve, closer to what the scene was lit with.
- The weighted copy and the upsample of a level are one pass (they were two passes with blending before).
- A first level with weight 0 (the default of a new Environment) is not upsampled at all: the composite pass reads the
  result of the second level with linear filtering.

## Stage Kit

`Stage` reads the setting. With it off, Stage keeps its workarounds (studio sky written at a quarter and
brightened by 4, `use_hdr_2d`, glow threshold and gain); with it on it skips them and the Compatibility look matches
Forward+ closely. The Stage Kit project template has the setting on.

## Test

```sh
# Needs a GPU driver or LIBGL_ALWAYS_SOFTWARE=1, and xvfb-run on a headless machine.
tests/compat_hdr_look/run.sh <godotn binary>
```

Runs the same scene twice in the Compatibility renderer. Off: sky energy 1 and 4 render the same (clipped), glow is
zero 30 px from a small bright dot. On: energy 4 is about 3.7 times brighter, the glow reaches 30 px and still has 0.05 or more at 100 px (Forward+ about 0.22).

To measure the cost on the PC, run any glow scene (`tools/godot-noa/test_stage_kit.sh`) with the setting on
and off and compare frame times in the visual profiler (`Render > Glow` entries) or with GPU timestamps.

## Existing projects stay the same

`tests/compat_unchanged/run.sh <binary built from master> <binary under test>` renders seven fixed Compatibility scenes with both
binaries (sky and reflections, directional shadow, omni shadow, glow, fog, vertex colours, spot shadow) with `hdr_look` off.
Expected: all identical except `spot`, which must differ (the spot shadow bias fix).

## Frame time

`tests/compat_hdr_look/bench.sh <binary> [runs]` measures the median frame time (off and on alternate) of a sky, reflection and glow scene at
1920x1080, vsync off, with `hdr_look` off and on. Run it on a real GPU; the result has never been measured on one.
