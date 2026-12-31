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

1. **Two-colour image: colour split inaccurate.** In the LTC method the texture is read with a single filtered lookup at the intersection of the mean direction (`fetch_ltc_filtered_texture_with_form_factor`), not as an integral over the surface. Single-colour images are exact, a red/blue image is not: wall at x=-1.5, distance 3 m, energy 2, value (R, B) against integral: Forward+ (0.03, 0.04) against (0.040, 0.093), Mobile (0.01, 0.07). At 1 m: Forward+ (0.11, 0.17), Mobile (0.07, 0.26) against (0.131, 0.392). Forward+ mixes the colours more than Mobile and both lose total brightness, although both use the same shader code (Mobile with `half`). Cause found and fixed with the setting `rendering/lights_and_shadows/area_light/accurate_texture` (see below): one lookup at the mean direction, and different atlas mip chains per renderer.
2. **Forward+ blurs more than Mobile: cause is the mip chain (fixed with the setting).** The smaller levels of the picture atlas are built in `TextureStorage::update_area_light_atlas` with a Gaussian blur that is a different shader per renderer: Forward+ uses a compute blur (7 taps, sigma about 2 texels per level), Mobile a raster blur (13 taps, about 1 texel). Measured with a forced mip level (distance 3 m, blue value): levels 0 and 1 are the same in both, 0.13; level 2 Forward+ 0.09, Mobile 0.13; level 3 Forward+ 0.06, Mobile 0.10.
   Reflection on a smooth floor (white metal, light 2 m above the floor, energy 2, at the mirror point).** Roughness 0.05: sharp image, correct side (red at +X), Forward+ (1.00, 0.02, 0.05), Mobile (1.00, 0.02, 0.02). Roughness 0.15: Forward+ (0.57, 0.02, 0.29), Mobile (0.99, 0.02, 0.12). Forward+ blurs the image halves much earlier than Mobile with rising roughness and gets darker. Roughness 0.7: Forward+ (0.08, 0.00, 0.06), Mobile (0.12, 0.00, 0.05).
3. **Near field.** Calibration against a wall gives the same brightness as the integral in the far field only with the factor π (not π/2): the surface uses π. Below about 0.2 m distance the floor value is far below the integral (dead zone, not investigated).
4. **Swapping the image at run time.** The cost of recomputing the atlas cannot be measured in the cloud (no GPU). Swapping works (`follow`); the surface follows in the same frame.

## SDFGI and BBLight

The surface itself is excluded from GI, so its light is not counted twice (SDFGI evaluates the light with its texture itself). Only the setup is measured (mode set to `GI_MODE_DISABLED`); a measurement with SDFGI running is pending on a PC. Check: a scene with SDFGI and a visible surface in a room, then switch `area_show_surface` on and off: the indirect brightness of the walls must stay the same.

## Setting `rendering/lights_and_shadows/area_light/accurate_texture`

Off by default (existing projects look the same), on for new projects, restart needed. Works in Forward+ and Mobile. Two parts:

- **Box mip chain:** the levels of the picture atlas are made by bilinear halving of the previous level (exactly the 2x2 mean), the same in both renderers, instead of the Gaussian that differs per renderer.
- **4 x 4 weighted lookups:** the light reads the picture at 16 points spread over the visible part of the light, each with the weight cos / distance^2 of its position (the weight the diffuse integral gives it), averaged. Cost: 16 picture lookups instead of 1 per pixel and picture area light.

Measurement `--scene=picture --le=2` (R, B; wall at x=-1.5), integral against off against on:

| Distance | Integral | Forward+ off | Mobile off | Forward+ on | Mobile on |
|---|---|---|---|---|---|
| 1 m | (0.131, 0.392) | (0.11, 0.17) | (0.07, 0.26) | (0.14, 0.38) | (0.14, 0.38) |
| 3 m | (0.040, 0.093) | (0.03, 0.04) | (0.01, 0.07) | (0.05, 0.09) | (0.05, 0.09) |

Reflection (`--scene=reflect --metal`, roughness 0.15 and 0.3): with the setting both renderers agree (mirror point (1.00, 0.02, 0.04) at 0.15), single-colour pictures stay exact (grey 0.5: 0.03 against 0.028). The 4 x 4 lookups are fixed; fewer (2 x 2) are cheaper but less accurate (wall 3 m, Forward+ (0.03, 0.04)). Compatibility does not light with the picture and is unchanged.
