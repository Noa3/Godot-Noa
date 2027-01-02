# Supersample filter (3D scale above 1.0)

**Status: option, off by default. Checked on lavapipe and on the test PC (AMD iGPU, RTX 5090). Not merged yet.**

Upstream shrinks a 3D picture rendered above window size (`scaling_3d_scale` > 1.0) with the plain bilinear filter. At a whole factor such as 2.0 that is a fair box filter; at factors like 1.5 it is uneven, and thin lines and fine textures flicker. The setting below replaces the downscale with a four-tap filter. Nothing changes unless a project turns it on.

## Use

Project setting `rendering/scaling_3d/supersample_filter`:

| Value | Filter | Taps per window pixel |
|---|---|---|
| 0 (default) | Bilinear, as upstream | 1 (hardware) |
| 1 | Rotated Grid (four taps on a rhombus, each row and column of the pixel hit once) | 4 |

It is read every frame, so a script can change it at run time. It applies only when `rendering/scaling_3d/mode` is **Bilinear**, the scale is above 1.0 and the renderer is Forward+ or Mobile. Compatibility has no 3D scaling; FSR, DLSS and the other upscalers are unaffected.

## How it works

- The tonemapped picture is written at the internal (large) size into an intermediate buffer, then one extra pass averages the taps into the window. Filtering after the tonemapper matters: averaging tonemapped values is what anti-aliases bright edges properly.
- The extra pass is `copy_to_fb` with a new flag mode (`SUPERSAMPLE_GRID`), so there is no new shader. Works in multiview too.
- Cost: one intermediate buffer at the internal size and the extra pass (numbers below). FXAA and SMAA already use the same path when they are on.

## Test (lavapipe, Forward+)

Scene: 30 thin slanted white bars (about 0.4 window pixels wide) and a fine nearest-filtered checker plane at a grazing angle. Window 1280x720, scale 1.5 (internal 1920x1080). Reference: the same scene rendered at 3840x2160 and averaged 3x3 down to 1280x720 (box). Error is RMS over 0-255 colour values against that reference:

| Region | Bilinear | Rotated Grid |
|---|---|---|
| Thin bars | 16.8 | 10.1 |
| Checker plane (moire) | 56.8 | 37.3 |

So the error against the reference falls by about a third to 40 %, and the pictures show visibly less jagged bars and less moire. A 16-tap disc filter was tried as well and was not better than the four-tap grid in this scene (10.8 and 38.9), so it was dropped.

## Test on the PC (PR 1223 at 40b4486ee2)

Window 1280x720, scale 1.5 (internal 1920x1080), thin-wire scene:

- Value 0 matches master on both GPUs and all renderers.
- Value 1 lowers the shimmer on thin wires: the relative standard deviation of the summed wire darkness over 12 panning frames goes from 2.9 % to 1.6 % (for a single row 4.0 % to 1.7 to 2.0 %). The wires also come out about 48 % darker.
- Cost of value 1 over value 0: **AMD iGPU +0.71 ms in Forward+ (1.52 to 2.23 ms), +0.48 ms in Mobile (1.00 to 1.48 ms)**. The RTX 5090 showed about +0.01 ms, but the PC was busy, so that number is not a valid timing; treat it as "too small to see", not as a measurement.
- The extra pass reads the whole internal picture, so the cost grows with the internal size and is mostly bandwidth: it matters on integrated GPUs and phones, not on a desktop card.

## When it changes nothing

- At scale 1.0 or below the filter is never used (nothing is shrunk), so a picture at scale 1.0 is identical with value 0 and 1. The post-processing test scene (`tests/post_process`) defaults to scale 1; run it with `--scale=1.5` to see a difference. Checked on lavapipe with that scene: 26 to 45 thousand pixels change at scale 1.5 and 2.0, in Forward+ and Mobile, with and without a post-processing volume, whether the setting is in `project.godot` or set from a script at run time.
- Any other scaling mode than Bilinear (FSR, DLSS, Nearest, ...) keeps its own filter.

## Limits

- Quality was judged on one scene at one scale (1.5); cost on a phone GPU is not measured (the iGPU numbers above are the closest indication).
- Moire on the checker is reduced, not removed; the reference itself (3x3 box) is not a perfect filter either.
