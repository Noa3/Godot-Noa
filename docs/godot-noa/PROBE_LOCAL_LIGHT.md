# Reflection probes: brightness matched to the local light

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 1.

## Finding

A reflection probe shows the room as it was captured, and every surface in its box gets that picture with the same brightness. A corner that receives a tenth of the light of the room still shines with the full reflection.

What Godot (and our `specular_occlusion/relative_to_environment`) did about it: the reflection is dimmed by the **absolute** brightness of the ambient light (`min(luminance * 8, 1)` on the occluded ambient light), or, with the relative setting, by that brightness divided by the ambient light of the **environment**. Neither compares the light at the surface with the light at the probe:

* In a dim room the absolute form dims all reflections, also where nothing is occluded.
* The relative form is measured against the sky, and it saturates: anything above one eighth of the environment light keeps 100 % of the reflection. Measured below, an ambient occlusion of 0.1 left the reflection at 100 %.

## What changed

Project setting `rendering/reflections/reflection_probe/match_local_light` (Forward+ only; default off, on in new projects; needs a restart).

1. **Measuring.** While a probe is captured, the scene shader writes the luminance of the ambient light that lights each surface (sky, lightmaps, ambient occlusion; before the albedo) into the alpha channel of the capture, encoded as `0.005 + luminance * 0.49`. Pixels that hold no lit surface (sky, unshaded surfaces, transparent surfaces) keep alpha 1 or 0 and are left out. A compute pass (`probe_light_meter.glsl`, one workgroup, 6 x 16 x 16 samples weighted by solid angle) averages it and stores one float per atlas layer in a small buffer. Nothing is read back to the CPU.
2. **Passing it on.** The reflection data buffer is rebuilt on the CPU every frame in sorted order. A second tiny compute pass (`probe_light_patch.glsl`) copies the stored value of each probe into the field that was `pad0` (`light_reference`), so the shaders need no extra binding.
3. **Using it.** `reflection_process` adds the reference of each probe to a weighted sum (weight = the blend weight of the reflection). Where the light at the surface (ambient light before a probe replaces it, times ambient occlusion) is `L` and the reference is `R`, the ratio `r = clamp(L / R, 0, 1)` acts like ambient occlusion in the roughness aware specular occlusion of Lagarde and Rousiers (Moving Frostbite to PBR, 2014): `saturate(pow(NdotV + r, exp2(-16 * roughness - 1)) - 1 + r)`. Smooth surfaces seen head on keep more, rough ones follow `r`. The result replaces the old specular occlusion by the blend weight of the probes, so at the edge of a probe it fades back.

The ratio does not depend on the absolute light level (measured at ambient 0.08 and 0.3: same result), and with a uniformly lit room it is 1 everywhere, so nothing changes there.

Existing projects render as before: the define is not compiled in, nothing is measured, and the alpha of probe captures stays as it was.

## Measurement

`tests/probe_light`: a room with a shaded floor and walls (ambient light only), a probe, two rough metal spheres (roughness 0.3) under a red unshaded ceiling. Sphere A is plain, sphere B has an occlusion texture of 0.1. Linear red of the pixel that reflects the ceiling, Forward+ (software Vulkan). The test converts the picture from sRGB first (a value of 0.5 in the shader shows as 0.737 in the picture; the first runs of this work compared encoded values).

| ambient | relative to environment | match | A | B | B / A |
|---|---|---|---|---|---|
| 0.08 | off | off | 0.973 | 0.445 | 0.46 |
| 0.08 | off | **on** | 0.973 | 0.102 | 0.10 |
| 0.08 | on | off | 0.973 | 0.973 | 1.00 |
| 0.08 | on | **on** | 0.973 | 0.102 | 0.10 |
| 0.3 | off | off | 0.973 | 0.973 | 1.00 |
| 0.3 | off | **on** | 0.973 | 0.102 | 0.10 |

The expected value for B is the light ratio, 0.1. Roughness: at 0.05 B keeps 0.058, at 0.8 it keeps 0.078 (old: 1.00 and 0.73). `UPDATE_ALWAYS` gives the same 0.105. Mobile and Compatibility are unchanged with the setting on (identical pictures).

Realtime GI (`--sdfgi`, `--voxelgi`, `--toggle` run GI off, on, off again; linear red, B/A):

| Case | B/A |
|---|---|
| no GI, match on | 0.105 |
| SDFGI on, match on | 1.000 (skipped, same as match off) |
| baked VoxelGI on, match on | 0.691 (skipped, same as match off) |
| toggled off → on → off | 0.105 → 1.000 → 0.105 (SDFGI), 0.105 → 0.691 → 0.105 (VoxelGI), no errors |

## Limits

* **Forward+ only.** Mobile renders probes into a 10 bit buffer with a 2 bit alpha channel; the measurement cannot travel there. Compatibility has no compute pass. Both keep the old behaviour.
* **The capture sees what a probe capture sees.** Light from SDFGI and VoxelGI is not part of a probe capture, and the capture of an *interior* probe has no sky ambient light. The reference is therefore the sky or lightmap ambient light of the surroundings; the local light at the surface should come from the same kind of source. Because of that, the renderer **skips the match automatically on every pixel that SDFGI, BBLight (which builds on SDFGI) or VoxelGI lights** (the shader sets a flag where it reads that light), and the surface keeps the old behaviour there. The switch is per pixel and per frame, so turning a GI on or off at runtime needs no restart and leaves no stale state (the probe's reference is measured without GI in any case). Lightmapped levels and ambient occlusion are what the match is built for.
* A probe with no measurement (nothing but sky in view, or the probe is not captured yet) has reference 0 and behaves as before.
* Transparent and unshaded surfaces do not count. Transparent ones with alpha below 1 blend into the alpha channel and can disturb the average slightly; they are rare in a probe capture.
* Baked probes store the reference in the file (see [PROBE_BAKED.md](PROBE_BAKED.md)); bake again after turning the setting on.
* Not measured: GPU cost (one 64 thread workgroup per capture, one tiny dispatch per frame, a few instructions per pixel).

## Checking

```
godot --path tests/probe_light --rendering-method forward_plus
```
with `reflections/reflection_probe/match_local_light=true` (and false) as a line under `[rendering]` in `project.godot`. Expected `B / A` about 0.10 with the setting on. Arguments: `--ambient=`, `--rough=`, `--ao=`, `--always`, `--out`.
