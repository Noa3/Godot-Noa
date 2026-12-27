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

The scene shader gets a specialisation constant `RADIANCE_IS_LINEAR`; reflections, ambient light and
the sky cubemap filter skip the sRGB conversion when it is set. Nothing else in the lit path changes.

Not done: Forward+ multiplies the glow input by the tonemap exposure before the threshold; Compatibility does not (about 10 % at exposure 1.1).

## Cost

Measured nowhere yet (this was developed on a CPU rasteriser; real timings come from the PC). By
construction:

* **GPU time, glow** (only with glow enabled): the old chain was 4 downsample + 3 upsample passes at
  shrinking sizes. The new chain is 7 downsample passes plus, for each of levels 0 to 5, one weighted copy and one
  additive upsample. That is about one extra half resolution pass (level 0 copy) plus tiny passes for the three
  new smallest levels. Expect well below 0.3 ms at 1080p on a mid-range GPU; to be measured.
* **GPU time, sky**: the same number of cubemap passes as before; one texture format changed. No cost per frame
  unless the sky is re-rendered (realtime sky or changed sky shader).
* **Memory, sky**: R11F_G11F_B10F is 32 bits per texel, exactly as RGB10_A2, so the radiance cubemaps do not
  grow (RGBA16F would double them; it is not used).
* **Memory, glow** (only with glow enabled): result textures for levels 0 to 5, about 1.33x the size of level 0
  (about 2.8 MB at 1080p in 10 bit, 5.5 MB with `use_hdr_2d`), plus about 1.3 % for the three extra levels.
* **Fallback**: without `EXT_color_buffer_float` (some old mobile GPUs, rare on WebGL2) the sky stays RGB10_A2 and
  only the wide glow is used. With the setting off nothing changes at all, including memory.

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
zero 30 px from a small bright dot. On: energy 4 is about 3.7 times brighter and the glow reaches 30 px.

To measure the cost on the PC, run any glow scene (`tools/godot-noa/test_stage_kit.sh`) with the setting on
and off and compare frame times in the visual profiler (`Render > Glow` entries) or with GPU timestamps.

## Existing projects stay the same

`tests/compat_unchanged/run.sh <binary built from master> <binary under test>` renders seven fixed Compatibility scenes with both
binaries (sky and reflections, directional shadow, omni shadow, glow, fog, vertex colours, spot shadow) with `hdr_look` off.
Expected: all identical except `spot`, which must differ (the spot shadow bias fix).

## Frame time

`tests/compat_hdr_look/bench.sh <binary> [runs]` measures the median frame time of a sky, reflection and glow scene at
1920x1080, vsync off, with `hdr_look` off and on. Run it on a real GPU; the result has never been measured on one.
