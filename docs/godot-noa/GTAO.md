# GTAO: a second kind of ambient occlusion

Forward+ used to have only the adaptive SSAO (Intel ASSAO). `Environment` now has the property `ssao_method`:

| Value | Method | Note |
|---|---|---|
| `SSAO_METHOD_ASSAO` (default) | the previous SSAO | existing projects look the same |
| `SSAO_METHOD_GTAO` | ground-truth AO | own compute shader `shaders/effects/gtao.glsl` |

The property appears only in the Forward+ renderer. Mobile and Compatibility have their own, cheaper AO and are unchanged.

## What GTAO does

The only source is the paper "Practical Realtime Strategies for Accurate Indirect Occlusion" (Jimenez, Wu, Pesce, Jarabo, 2016). No foreign code is taken over, not even from the sample implementations, so `COPYRIGHT.txt` does not change.

- For each pixel a few slicing planes are laid through the hemisphere (directions in the image, rotated per pixel with a 4x4 Bayer pattern).
- In each plane the horizon is searched in both directions (depth buffer, quadratic step distribution, offset per pixel).
- The visible part of the hemisphere is computed analytically per plane as a circular arc with cosine weighting. The darkening therefore does not depend on a sample count as with the random method.
- A falloff at the edge of the radius (factor 0.615) makes distant thin occluders count less.
- Then a plane-aware blur (X first, then Y, radius 4). `ssao_sharpness` controls the edge tolerance.
- Same settings as SSAO: `ssao_radius`, `ssao_intensity`, `ssao_power`, `ssao_sharpness`, `ssao_light_affect` (AO still weakens only indirect light) and the quality levels.

Quality levels (planes / steps per side): very low 2/4, low 2/6, medium 3/8, high 4/10, ultra 6/12. "Half size" applies only to ASSAO; GTAO always runs at full size.

## Measurement (cloud, software Vulkan, values only, no timings)

Test: `tests/gtao`, a white floor next to a 10 m high white wall, ambient light only, radius 2. Measured is the floor brightness with AO divided by without AO, at distance d from the wall. Reference: Monte Carlo (200,000 cosine-weighted rays, hits only within the radius).

| Distance d | Reference | SSAO | GTAO |
|---|---|---|---|
| 0.1 | 0.534 | 0.730 | 0.573 |
| 0.25 | 0.581 | 0.783 | 0.653 |
| 0.5 | 0.659 | 0.843 | 0.778 |
| 1.0 | 0.805 | 0.955 | 0.922 |
| 1.5 | 0.927 | 1.000 | 0.973 |
| 2.0 | 1.000 | 1.000 | 0.991 |

GTAO is closer to the reference than SSAO everywhere, but still darkens a little too little in the middle range (falloff at the radius edge). Noise (spread along the wall, distance 0.5): GTAO medium 0.0044, SSAO 0.0062. Very low is noticeably noisier (0.0129).

Picture: `/mnt/project-files/ao/ao_vergleich.png` (off / SSAO / GTAO, same scene).

## Open

- Frame time (ms) on a PC: SSAO against GTAO per quality level, 1080p and 4K.
- HBAO as a second method (own implementation after the paper; NVIDIA HBAO+ is under the NVIDIA 1-Way licence and is not used). Kept only if it is faster than GTAO at similar quality or better than SSAO at the same time.
- A cheap mobile variant, AO by ray tracing. The volume override (method, radius, strength, power with blending) is `PostProcessAmbientOcclusion` in the module `post_process`, see `POSTPROCESSING.md`.

## Checking on a PC

```
godot --path tests/gtao --rendering-method forward_plus -- --method=assao
godot --path tests/gtao --rendering-method forward_plus -- --method=gtao --quality=2
```

Output line `GTAO method=... d=<distance>:<measured>/<reference>`. Optional `--out=image.png`, `--view=top`.
