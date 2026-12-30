# AreaLight3D: visible emitter surface (`area_show_surface`)

An `AreaLight3D` lights the scene but is itself invisible. With `area_show_surface = true` the light also draws its own surface: a rectangle of size `area_size` that shows `area_texture`, light colour and energy, faces the light direction (-Z) and follows every change (colour, energy, size, texture, `area_normalize_energy`, negative light). The switch is **off** by default; existing scenes do not change. There is no node of its own: the surface is an internal, unsaved child node of the light.

## What the surface does and does not do

- It does not emit light itself: the light still comes from the `AreaLight3D`. The surface is only its picture.
- It casts no shadow (`SHADOW_CASTING_SETTING_OFF`) and does not occlude its own light (measured, see below).
- It is excluded from SDFGI, VoxelGI and LightmapGI (`GI_MODE_DISABLED`). SDFGI evaluates area lights with their texture itself; without the exclusion the bright surface would feed light into the probes a second time as an emissive surface. BBLight builds on SDFGI and inherits this.
- It is unshadowed and computes the radiance `L = colour * energy * π / area` (energy divided by the area when `area_normalize_energy` is on). This is the radiance a white Lambert wall needs to show, at a distance with `area_attenuation = 2.0`, as much light as the light throws on it (far field).
- Compatibility: the same surface, with its own sRGB conversion in the shader. The texture does not light the scene there (no texture LTC); the surface shows it anyway.

## Measurements (cloud, software Vulkan/llvmpipe, `tests/area_light`)

Run: `godot --path tests/area_light --rendering-method forward_plus -- --scene=<name> [options]`, scenes `calibrate`, `picture`, `reflect`, `follow`.

| Measurement | Forward+ | Mobile | Compat |
|---|---|---|---|
| Surface shows the light's radiance (`calibrate`, distance 0.3 to 2 m, ratio) | 0.98 to 0.996 | same | same |
| White wall, no texture, measured value against integral (`picture --no-texture --le=0.5`) | 0.03 against 0.033 | same | 0.03 |
| Single-colour texture (white, grey 0.5, red), wall brightness against integral | matches (0.13/0.03/0.13 against 0.132/0.028/0.132) | same | texture without effect (intended) |
| Surface, image halves red/blue, from the front | red left of the viewer, 0.78/0.01/0.01 | same | same |
| Shadow on: wall exactly as bright as without (`follow --shadow`) | yes | yes | no shadows in Compat |
| Follows at run time: colour, energy ×2 (wall ×2), swap texture, size, normalise, negative, switch off (child disappears) | yes | yes | yes |

## Quality findings (not fixed)

1. **Two-colour image: colour split inaccurate.** In the LTC method the texture is read with a single filtered lookup at the intersection of the mean direction (`fetch_ltc_filtered_texture_with_form_factor`), not as an integral over the surface. Single-colour images are exact, a red/blue image is not: wall at x=-1.5, distance 3 m, energy 2, value (R, B) against integral: Forward+ (0.03, 0.04) against (0.040, 0.093), Mobile (0.01, 0.07). At 1 m: Forward+ (0.11, 0.17), Mobile (0.07, 0.26) against (0.131, 0.392). Forward+ mixes the colours more than Mobile and both lose total brightness, although both use the same shader code (Mobile with `half`). Cause open, probably mip selection (`lod`) and the edge handling in the atlas.
2. **Reflection on a smooth floor (white metal, light 2 m above the floor, energy 2, at the mirror point).** Roughness 0.05: sharp image, correct side (red at +X), Forward+ (1.00, 0.02, 0.05), Mobile (1.00, 0.02, 0.02). Roughness 0.15: Forward+ (0.57, 0.02, 0.29), Mobile (0.99, 0.02, 0.12). Forward+ blurs the image halves much earlier than Mobile with rising roughness and gets darker. Roughness 0.7: Forward+ (0.08, 0.00, 0.06), Mobile (0.12, 0.00, 0.05).
3. **Near field.** Calibration against a wall gives the same brightness as the integral in the far field only with the factor π (not π/2): the surface uses π. Below about 0.2 m distance the floor value is far below the integral (dead zone, not investigated).
4. **Swapping the image at run time.** The cost of recomputing the atlas cannot be measured in the cloud (no GPU). Swapping works (`follow`); the surface follows in the same frame.

## SDFGI and BBLight

The surface itself is excluded from GI, so its light is not counted twice (SDFGI evaluates the light with its texture itself). Only the setup is measured (mode set to `GI_MODE_DISABLED`); a measurement with SDFGI running is pending on a PC. Check: a scene with SDFGI and a visible surface in a room, then switch `area_show_surface` on and off: the indirect brightness of the walls must stay the same.
