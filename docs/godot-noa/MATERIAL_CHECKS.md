# Materials, shadows and reflections: review and ranking

Based on the source of Godot 4.9-dev (the fork's master). Everything here was read in the code. Numbers are backed by small Python calculations (Monte Carlo integration of the lighting formulas) and, where noted, by test images. The ranking is ordered by benefit for the image, not by effort.

Rule for everything here: a fix that changes the image is a **setting** that is **off** for existing projects and **on** for new projects where sensible (list `EditorNode::get_initial_settings()`).

## What is already good (do not touch)

- Forward+ compensates multiple scattering (DFG texture, `get_energy_compensation`), and has specular occlusion, clear coat, anisotropy and a roughness limiter against sparkle (which also sees the normal map).
- The import optionally creates roughness mipmaps from the normal map (`Image::generate_mipmap_roughness`, Toksvig-like) and preserves alpha coverage in mipmaps.
- Normal maps are applied with an unnormalised TBN according to MikkTSpace.

## Ranking

| # | Finding | Place in the code | Effect | Effort | Risk |
|---|---|---|---|---|---|
| 1 | **Mobile and Compatibility have no multiple scattering.** Rough metals are too dark there, not in Forward+. The difference between the three renderers is visible. | `scene_forward_mobile.glsl` (`light_compute(..., hvec3(1.0), ...)`), `drivers/gles3/shaders/scene.glsl` (`light_compute`, no `energy_compensation`) | White-furnace test: a white metal sphere should show 1.0 everywhere. Without compensation it falls to about 0.3 to 0.45 at roughness 1.0. | S | low (setting, off for old projects) |
| 2 | **Soft directional-light shadows blend across the whole cascade**, not only at the end. Cascade 1 gives sharp shadows only at the start; at the end the coarser cascade 2 already applies. All other paths (hard shadows, Mobile, Compatibility) blend only over the last 10 %. | `scene_forward_clustered.glsl`, branch `sc_use_directional_soft_shadows() && softshadow_angle > 0`, `blend = smoothstep(0.0, split_offsets.x, depth_z)` | mid distances get needlessly blurry and flickering shadows once `blend_splits` is on | S | low |
| 3 | **Specular occlusion depends on the brightness of the ambient light**, not on occlusion. If ambient light is dark (night, small ambient energy), reflections of sky and probes vanish even at AO = 1. | `scene_forward_clustered.glsl` and `scene_forward_mobile.glsl`, branch without `BENT_NORMAL_MAP_USED`, "Luminance of ambient light" with magic number 10 | Reflections on non-metallic surfaces are missing in dimly lit scenes. Intended for interiors with GI, wrong for sky light. | M | medium (changes the image, needs a setting) |
| 4 | **Triplanar normal maps are misaligned.** The three projections are blended in the mesh's tangent plane, not in the projection's plane. On cliffs, CSG and terrain, bumps point in the wrong directions. | `scene/resources/material.cpp`: `triplanar_texture()` and `NORMAL_MAP = triplanar_texture(texture_normal, ...)` | wrong lighting on all triplanar materials with a normal map | M | medium (changes the image). **Implemented:** [TRIPLANAR_NORMALS.md](TRIPLANAR_NORMALS.md) |
| 5 | **Detail normal map replaces the main normal map** instead of lying on top of it (`mix` of the encoded normals). Where the detail covers, the base shape is gone. | `material.cpp`, `detail_norm = mix(NORMAL_MAP, detail_norm_tex.rgb, detail_tex.a)` | details look flat or destroy the base normal map's shape | S | medium (changes the image); `MaterialKey` has hardly any free bits, hence a project setting |
| 6 | **The DFG texture and direct light do not match.** The texture uses a simple Schlick-GGX occlusion with k = α/2, direct light the height-correlated one. The albedo E deviates at roughness 1 by up to 27 % (0.56 instead of 0.76 at a grazing view), so the compensation is too strong there. | `integrate_dfg.glsl` (`geometry_schlick_ggx`) | rough metals too bright at grazing edges | S | low to medium (changes the Forward+ image slightly) |
| 7 | **Burley diffuse creates energy.** The default method (`DIFFUSE_BURLEY`) is not renormalised: at roughness 1 the albedo is 1.04 head-on and 1.38 at a grazing view. | `scene_forward_lights_inc.glsl`, `DIFFUSE_BURLEY` | white rough surfaces glow too bright at the edges | S | medium (every material changes; artists are used to it). **Implemented** as a setting (off for old, on for new projects): [BURLEY_DIFFUSE.md](BURLEY_DIFFUSE.md) |
| 8 | **Mobile and Compatibility have no multi-bounce occlusion** (`multi_bounce_occlusion` applies only in Forward+, as the docs also say). Bright walls look too dark in corners. | `scene_forward_mobile.glsl` and `scene.glsl`, `ambient_light *= ao` | bright interiors on Mobile | S | low (the setting already exists) |
| 9 | **Reflection probes: box projection without roughness.** Rough surfaces also get the sharp box projection, so blurred reflections swim. | `scene_forward_lights_inc.glsl`, `reflection_process` | weak, only indoors with box probes | M | low. **Re-measured, not confirmed:** see [REFLECTION_PROBE_ROUGHNESS.md](REFLECTION_PROBE_ROUGHNESS.md) |
| 10 | **Mobile: division by roughness** in the occlusion with bent normal (`/ roughness`); at roughness 0 NaNs are possible. | `scene_forward_mobile.glsl`, `BENT_NORMAL_MAP_USED` | rare, only with a bent normal map | XS | low |

Not yet checked and therefore not in the list: SSR noise and gaps (the roughness falloff at 0.6 to 0.7 is fixed), shadow bias for omni and spot, texture compression quality in the import.

## Item 1: multiple scattering for Mobile and Compatibility

Project setting `rendering/lights_and_shadows/multiscatter_specular/enabled`. Default **off**, in new projects **on**. Forward+ always does it; the setting has no effect there.

- Neither renderer has a DFG texture. They therefore get a polynomial fit (15 coefficients) to the same directional albedo that `integrate_dfg.glsl` computes. The mean error of the compensation factor is under 2 %, in the worst case (grazing view at medium roughness) about 10 %.
- As in Forward+, the factor is `1 + f0 * (1 / E - 1)` (Filament). It applies to direct light (all light types) and to indirect specular light.
- Cost: about 25 arithmetic instructions per pixel, only when the setting is on.
- Test: `tests/multiscatter_specular` (white-furnace test). Measured with software Vulkan (lavapipe) and software OpenGL (llvmpipe), mean brightness of the ten spheres (roughness 0.1 to 1.0) relative to the world. Ideal is 1.000 everywhere.

| Renderer, setting | Roughness 0.1 | 0.3 | 0.5 | 0.7 | 0.9 | 1.0 |
|---|---|---|---|---|---|---|
| Forward+ (always on) | 0.988 | 0.988 | 0.988 | 0.988 | 0.988 | 0.988 |
| Mobile, off | 0.921 | 0.820 | 0.718 | 0.555 | 0.497 | 0.444 |
| Mobile, on | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 |
| Compatibility, off | 0.950 | 0.839 | 0.722 | 0.566 | 0.507 | 0.452 |
| Compatibility, on | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 | 1.000 |

Direct light only (sun, black world, option `--light`), brightness of the spheres:

| Renderer, setting | 0.1 | 0.3 | 0.5 | 0.7 | 0.9 | 1.0 |
|---|---|---|---|---|---|---|
| Forward+ | 0.051 | 0.259 | 0.524 | 0.739 | 0.918 | 0.973 |
| Mobile, off | 0.050 | 0.255 | 0.489 | 0.583 | 0.441 | 0.375 |
| Mobile, on | 0.050 | 0.256 | 0.523 | 0.736 | 0.910 | 0.971 |
| Compatibility, off | 0.030 | 0.241 | 0.483 | 0.584 | 0.445 | 0.376 |
| Compatibility, on | 0.030 | 0.242 | 0.516 | 0.731 | 0.908 | 0.972 |

With the setting, Mobile is within 1 % of Forward+. Compatibility is darker at small roughness because its highlight is shaped differently (not part of this fix).
- Run the test: `godot --path tests/multiscatter_specular --rendering-method mobile -- --frames=20 [--light] [--out=image.png]`. The setting is in the test project's `project.godot`.

Rebuilding or refitting: the coefficients come from a fit to the DFG texture's table. Whoever changes `integrate_dfg.glsl` (item 6) must refit them.

## Area light with a texture (AreaLight3D)

See `AREA_LIGHT_SURFACE.md`. Fixed with the setting `rendering/lights_and_shadows/area_light/accurate_texture`: Forward+ and Mobile built the smaller picture levels with different blurs, and the texture was read as one point lookup (colour split inaccurate at high contrast). Compatibility: the texture does not light.
