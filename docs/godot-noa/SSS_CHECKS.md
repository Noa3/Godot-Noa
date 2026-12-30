# Subsurface scattering: review and improvement

What Godot has was checked with the test `tests/sss` (Forward+, software Vulkan in the cloud, values and images only, no timings).

## What Godot has

| Part | Where | Renderer |
|---|---|---|
| Blur in the image (diffusion profile, 3 stages, skin profile with wider red) | `shaders/effects/subsurface_scattering.glsl`, separate diffuse/specular buffers | Forward+ only |
| Transmittance (light shining through thin parts): thickness from the shadow map, Gaussian falloff `exp(-(8.25·z/depth)²)` | `scene_forward_lights_inc.glsl` | Forward+ and Mobile |
| Compatibility | nothing | – |
| Cost | two compute passes at full size, 5 to 12 samples per side per stage | – |

## Measurements

1. **Vertically the kernel is 1.78 times narrower than horizontally.** The step is computed in UV units; at 16:9 one UV unit is fewer pixels in y than in x. Red glow behind the terminator of a sphere, pixels from the boundary: light from the side 0:0.0074 8:0.0030 24:0.0010; light from above 0:0.0041 8:0.0010 16:0.0000. The spot is an ellipse.
2. **Light runs across depth edges.** Red sphere (SSS) in front of a large green sphere (SSS): on the green sphere red rises at the edge to 0.237 (linear), visible as a bright halo around the red sphere. There is no depth comparison; only the alpha channel (non-SSS material) stops the sampling.
3. **Transmittance works** and is stable when the depth fits the thickness. Leaf, light from behind, shadow on: centre 0.0103 (off) → 0.4125 (on). Candle with a light behind: visible orange glow. Ear of the head: red 0.28 → 0.71. Pitfalls: without shadow on the light there is no transmittance (the thickness comes from the shadow map); the depth is the thickness at which the light is completely gone, divided by about 8 (depth 0.5 lets nothing through after about 6 cm); the default shadow offset 0.05 counts as thickness for very thin parts.
4. **Texture sharpness:** the blur also mixes the albedo texture (default values): the contrast of a fine checker pattern stays at 91 % with the skin profile, 82 % without. No change needed; separating lighting and albedo would need another buffer.
5. **Motion:** the blur is deterministic (no randomness, no history across frames), so stable. The noise at the ear's edge in the head image comes from the shadow-map sampling of the transmittance.
6. **Width:** with the default values (scale 0.05, depth blend 0.01) the width is almost fixed in screen pixels (about 40 px at 1152 px width), independent of distance. This is an artistic control, not changed.

## Improvement (two project settings, off for existing projects, on for new ones)

- `rendering/environment/subsurface_scattering/round_kernel`: the vertical pass is widened by the aspect ratio. Measured: the glow vertically equals the horizontal one (0:0.0074 4:0.0041 8:0.0030 16:0.0010).
- `rendering/environment/subsurface_scattering/depth_aware`: every sample gets a depth comparison. If it lies behind a depth jump (more than a surface sloped about 55 degrees explains), its colour is replaced by the centre colour, so energy is kept and nothing runs across the edge. Measured: leak 0.237 → 0.0016, mean over the green sphere 0.00068 → 0.00000. Cost: one more depth lookup per sample (to be measured on a PC).

## Checking on a PC

```
godot --path tests/sss --rendering-method forward_plus -- --scene=leak|glow|terminator|texture|leaf|candle|head [--trans=1] [--skin=0] [--out=x.png]
```
Settings are in `tests/sss/project.godot` (set both lines `environment/subsurface_scattering/...` to `true`). Of interest: frame time of the SSS pass with and without `depth_aware`, a look at moving heads.

## Mobile and Compatibility: `wrap_light`

Mobile has no blur in the image, and neither does Compatibility. New setting `rendering/environment/subsurface_scattering/wrap_light` (off; on for new projects): every light on a material with SSS strength > 0 gets a wrap diffuse light per colour channel, normalised so the fully lit side stays the same and light is added only behind the terminator. Skin profile red 0.18, green 0.10, blue 0.04 times strength, otherwise 0.1 times strength. The same code is in `scene_forward_lights_inc.glsl` (Mobile) and `scene.glsl` (Compatibility, per-pixel lighting only).

Measured (sphere lit from the side, red in linear values, distance from the centre in radii): without wrap behind the boundary 0.0212 (ambient only); with wrap at 0.0: 0.178, at 0.15: 0.080, at 0.40 again 0.0212 (Mobile and Compatibility give the same values). With shadow on the light the wrap reaches less far (Mobile 0.065 instead of 0.080 at 0.15), because the shadow cuts off the self-surface: **shadow edges stay hard**, only the terminator becomes softer and warmer. Not a replacement for the real blur, but almost free for phones. To be measured on a PC/phone: frame time with and without.

## Transmittance: correct thickness (`exact_thickness`)

Finding: the shadow map is read at a point shifted by the light's "transmittance offset" (0.05 m) into the surface, and the measured distance is then used only with `abs()`. A thin part therefore always looks "about 5 cm thick", depths in the centimetre range do nothing, and the transmission is not monotonic in thickness. Measured (slab, light behind, depth 0.4, transmitted green; formula exp(-(8.25·d/depth)²) = 1 / 0.84 / 0.35 / 0.014 at 0 / 2 / 5 / 10 cm):

| Thickness | old (directional) | new (directional) | new, relative | new (omni), relative |
|---|---|---|---|---|
| 0 cm | 0.228 | 0.413 | 1.00 | 1.00 |
| 2 cm | 0.361 | 0.351 | 0.85 | 0.84 |
| 5 cm | 0.392 | 0.143 | 0.35 | 0.34 |
| 10 cm | 0.081 | 0.006 | 0.014 | 0.014 |

Old rises from 0 to 5 cm (peak at the offset) and is still 6 % instead of 1 % at 10 cm. New follows the formula. Setting `rendering/environment/subsurface_scattering/exact_thickness` (off; on for new projects): the offset times the angle to the light is added back. It applies to directional, omni and area lights (area not measured); spot lights are unchanged (there the surface depth is not shifted). Test: `--scene=slab --thick_cm=<n> [--light=omni] [--depth=0.4]`.

Presets for transmittance (skin, wax, leaf, marble, snow with thicknesses in centimetres) and an inspector hint if no light casts shadows are described in `MATERIAL_TYPES.md`.
