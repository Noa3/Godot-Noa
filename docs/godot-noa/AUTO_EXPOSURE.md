# Auto exposure measures the whole picture

Found while moving a game from Godot 4.8 to GodotN (Noa's engine notes, point 26): pictures rendered at a resolution scale of 0.67 came out 10 to 17 % darker than the same scene at full size.

## Cause

The automatic exposure (`CameraAttributesPractical`, Forward+) reduces the picture to one value in steps of 8 pixels. `Luminance::LuminanceBuffers::configure` (`servers/rendering/renderer_rd/effects/luminance.cpp`) divides the size by 8 at every step and drops the remainder, so the last block of each row and column of every step is never read:

| Picture | Width measured | Height measured |
|---|---|---|
| 1280×720 | 1280 → 160 → 20 → 2: 16 of 20 = 80 % | 720 → 90 → 11 → 1: 88/90 · 8/11 = 71 % |
| 1920×1080 | 1920 → 240 → 30 → 3: 24 of 30 = 80 % | 1080 → 135 → 16 → 2: 128 of 135 = 95 % |

What is dropped is always the right and bottom part of the picture, so the result depends on the size. The Mobile renderer (`prefer_raster_effects`) stretches its blocks over the whole picture and is not affected. This is upstream behaviour (Godot 4.8 has it too).

## Change

New project setting `rendering/camera/auto_exposure/measure_whole_picture` (restart needed):

- **off** (existing projects): nothing changes. The shader now sums weights next to the values, but with the old sizes every texel has the weight 1, which gives the same result as before.
- **on** (new projects, `EditorNode::get_initial_settings()`): the size of each step is rounded up and a texel counts with the number of pixels of the picture it covers (`luminance_reduce.glsl`, push constants `base_size` and `scale`), so every pixel has the same weight.

## Check

`tests/auto_exposure_whole_picture/run.sh <godot binary>` (needs a GPU or a software Vulkan driver): the left 80 % of the picture is dark (0.02), the right 20 % is bright (1.0). Off, the bright strip is not measured and the exposure follows the dark part only; on, it follows the average 0.216. The script prints the brightness of the dark part with the setting off and on; the ratio on/off should be about 0.093. Add `--resolution 1920x1080` to try the other size (measured: 0.092 as well, because the width is cut at 80 % there too). With `--flip` after `--` the bright part is on the left, where the old reduction does measure it; then on/off differ by about 1.25 (the new measurement includes the dark 20 %).
