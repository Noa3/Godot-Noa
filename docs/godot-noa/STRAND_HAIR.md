# StrandHairMaterial: hair as thin ribbons with per-strand lighting

A new class in the module `material_types` (`StrandHairMaterial`, a `ShaderPresetMaterial`). `HairMaterial` (cards with a strand texture) stays unchanged, and existing projects look the same. For hair that is geometry: one thin ribbon per strand.

## What it solves

1. **Lighting per strand (Marschner-like).** Primary highlight (slightly off the mirror direction), light through the strand (makes hair glow when backlit), a second, tinted highlight; plus a soft body (Kajiya-Kay, brightened with `scatter`, standing for scattering between strands). The strand direction comes from the ribbon itself (the direction in which V grows), so the mesh needs no tangents.
2. **Minimum width with coverage.** Strands are often thinner than a pixel and then break into single dots (the old man: 0.28 mm = 0.17 pixel). With `min_width_pixels` > 0 the ribbon is widened in the vertex shader to at least this pixel width and made transparent by the same ratio. Blending is normal (transparent pass, no depth writing). Compatibility blends in sRGB (its output is sRGB): a coverage of 0.2 would give only about 0.03 in linear light there, and thin hair came out half as bright (PC measurement `thin`: 0.2456 against 0.5099). There the coverage is raised with `pow(coverage, 1/1.6)`; 1/2.2 would be exact for one layer, but strands overlap. Measured `thin` (cloud = PC): 600 strands 0.585 (before 0.245, target 0.510), 200 strands 0.188 (target 0.224); Forward+ and Mobile unchanged.
3. **Root darkening and shadow leak.** Near the scalp the strands lie under the others (`root_darkening`). `shadow_leak` lets part of the light through shadows, because strands in the shadow map shade each other much more strongly than real hair.

## What the mesh needs

- V grows from the root to the tip (`tip_at_v_one`).
- Only for `min_width_pixels` > 0: `ARRAY_TANGENT` with the strand direction in xyz (model space, root to tip) and `ARRAY_TEX_UV2` with x = +1 on the ribbon side that lies in the direction `cross(tangent, normal)`, -1 on the other. `strand_width` and `tip_width_scale` must state the width in the mesh (0.28 mm, tip 0.07).

## Contrast: variation per strand and baked occlusion

Tuned only to mean brightness, hair looks like a uniform veil (beard in the cloud test: high-pass scatter 0.045 against 0.101 in Cycles, 99th percentile 0.65 against 0.91, no dark gaps). Two switches, both off (0), existing materials stay the same:

- `strand_variation`: every strand gets its own brightness (factor 0.35 to 1.65, mean 1) and a slightly different cuticle tilt, from `UV.x` (constant per strand in the mesh, random).
- `occlusion_strength` / `occlusion_power`: occlusion from `COLOR.a` (1 = open, 0 = deep in the hair). It darkens all strand lights and the ambient light. Strands of 0.3 mm are smaller than a texel in a shadow map, which is why the occlusion is baked into the mesh instead of computed from a shadow map.

What the content script must write: `COLOR.a = exp(-tau)` with `tau = k * sum of the strand segments in the cells along a ray`. The ray starts at the vertex and runs away from the skin (skin normal at the root, otherwise away from the head centre), 8 steps of 3 mm; in a grid of 3 mm cells the number of segments per cell is counted; choose k so the outermost strands get about 1 and the deepest about 0.1 (old man: k = 0.03). `COLOR.rgb` stays the strand colour (tone). With `occlusion_strength` 0, `COLOR.a` is ignored.

Test `--scene=volume` (4000 strands in a block, front open, back occluded), Forward+:

| variation | occlusion | Mean | High-pass scatter | 99th percentile |
|---|---|---|---|---|
| 0 | 0 | 0.556 | 0.078 | 0.687 |
| 0.8 | 0 | 0.565 | 0.158 | 0.956 |
| 0 | 1 | 0.258 | 0.190 | 0.651 |
| 0.8 | 1 | 0.262 | 0.210 | 0.831 |

Old man (cloud, beard mask below, Cycles in brackets), occlusion baked by script (recipe above), `strand_variation` 0.6, `occlusion_strength` 1, `occlusion_power` 1.5, `min_width_pixels` 0.7: high-pass scatter 0.045 to 0.059 (0.101), 99th percentile 0.65 to 0.71 (0.91), mean at `hair_color` 0.75 too high (0.40 against 0.33), so take about 0.62. The veil turns into individual silver strands with depth. A run with even more gloss (`primary_strength` 2.5, `occlusion_power` 2) only got darker (mean 0.23) and not more contrasty. The remaining gap to Cycles lies in the mesh: with one sample per pixel, many widened, semi-transparent ribbons average out, and skin shows through at cheek and jaw; denser or wider strands there help more than further shader values.

## Multiple scattering in hair: `multiple_scattering`

Light hair is a translucent medium: what the strands in front take from the light, they scatter onto the ones behind (forward scattering and bounces between neighbours, the "multiple scattering" of the dual scattering hair models). The baked occlusion (`occlusion_*`) darkens every hair colour the same way, so light hair looked like dark, see-through smoke inside. `multiple_scattering` (0 to 1, default 0 = the old picture) lifts the occlusion with the scattering albedo of the hair:

`light = occlusion ^ (1 - multiple_scattering * smoothstep(0.05; 0.6; albedo))`, per colour channel, with the albedo from hair colour, vertex colour, root and variation.

- Dark hair (albedo below 0.05, linear) stays unchanged, medium hair is lifted partly, light hair (from 0.6) is lifted fully to the unoccluded light at 1. The factor is never larger than 1: no strand gets more light than an unoccluded one, no energy is added (white furnace: white hair keeps exactly 100 % of the unoccluded value at 1).
- The factor applies to all lobes and the soft body, not only to the diffuse part. Compat computes it from the luminance of the albedo (one exponent instead of three).
- Cost: one branch on a uniform and, in the fragment shader, three `pow` and three `smoothstep` (about 40 ALU instructions, once per fragment, not per light); one more multiplication per light. Off (0) costs nothing. GPU time cannot be measured in the cloud.

Test `tests/hair_strands --scene=scatter` (block of the volume scene, occlusion on, share of the unoccluded light that is kept; hair_color as sRGB grey):

| Hair colour | `multiple_scattering` 0 | 0.5 | 1 |
|---|---|---|---|
| 0.05 (almost black) | 0.480 | 0.480 | 0.480 |
| 0.20 | 0.467 | 0.467 | 0.467 |
| 0.40 | 0.463 | 0.469 | 0.475 |
| 0.62 | 0.466 | 0.526 | 0.618 |
| 0.85 | 0.583 | 0.734 | 1.000 |
| 1.00 (white) | 0.678 | 0.824 | 1.000 |

Forward+, Mobile and Compat agree within a few percent (Compat 0.45 instead of 0.47 at value 0 is the known blending in sRGB).

Old man (project head b51a879a0a, Forward+, 700x880, area lights, linear; boxes beard x 267-467, y 640-733 and hairline x 253-453, y 213-267; Cycles in the same box: beard 0.329 with scatter 0.194, hairline 0.528). Cycles takes the vertex colour directly as the hair colour (mean 0.565 linear); in the engine this corresponds to `hair_color` 1.0:

| `hair_color` | `multiple_scattering` | Beard (mean, scatter) | Hairline |
|---|---|---|---|
| 1.0 | 0 | 0.146 / 0.142 | 0.302 |
| 1.0 | 0.5 | 0.197 / 0.161 | 0.302 |
| 1.0 | 0.8 | 0.292 / 0.189 | 0.302 |
| 1.0 | 1.0 | 0.473 / 0.303 | 0.302 |
| 0.8 | 0 | 0.117 / 0.106 | 0.299 |
| 0.8 | occlusion off | 0.401 / 0.249 | 0.300 |

With 0.8 at `hair_color` 1.0 the beard matches the mean and contrast of Cycles (0.292 against 0.329, scatter 0.189 against 0.194) without raising `hair_color`. The hairline (0.30 against 0.53) does not depend on the occlusion and stays: strands are missing there (mesh), not scattering.

## Light from behind: `diffuse_facing`

The soft body of the hair (`diffuse_strength`, `scatter`) knows no side, like a free cylinder: every strand gets about the same diffuse light from every direction (factor 0.5 to 1). In a mass of hair that is wrong: strands on the side facing away from the light lie behind the hair and the head, and the direction-free baked occlusion cannot know that. Result in the old man test (three-quarter view, back light and key light): hair on the shadow side 0.31 and 0.56 (Cycles 0.01), with the diffuse term at 0 only 0.03 and 0.12; the specular lobes (TT too) were not to blame.

`diffuse_facing` (0 to 1, default 0 = the old look) cuts the diffuse light with the ribbon normal, like a surface: factor `clamp((dot(N, L) + 0.25) / 1.25, 0, 1)`, mixed with 1 by the slider. N is the normal that points to the viewer (a ribbon has two sides, the winding of the mesh does not matter). The normal must point roughly outwards from the mass of hair; for hair cards that is the card normal, for free strands the slider is no use (leave it at 0).

`tests/hair_strands --scene=facing` (block of ribbons, grey 0.62, diffuse light only, light from the front, from the side and from behind), share of the brightness with light from the front:

| `diffuse_facing` | front | side (grazing) | behind |
|---|---|---|---|
| 0 | 0.520 | 1.00 | 1.00 |
| 0.5 | 0.465 | 0.67 | 0.55 |
| 1 | 0.414 | 0.25 | 0.00 |

Forward+, Mobile and Compatibility give the same values (±0.5 %). At 1 the light from the front drops by 20 % (the normal rarely points exactly at the light); to keep the brightness of the lit side, raise `diffuse_strength` accordingly.

## Area lights

Under `AreaLight3D`, `light()` runs only with the `LIGHT_AREA_*` built-ins; the hair uses them (lobes towards the light centre, intensity radiance times solid angle, lengthwise width widened by the light size). See `AREA_LIGHTS_CUSTOM_SHADERS.md`.

## Measurements (cloud, software Vulkan, `tests/hair_strands`)

`godot --path tests/hair_strands --rendering-method forward_plus -- --scene=lobes|rotate|thin [--frames=3] [--strands=N] [--widths=0,1.2]`

| Measurement | Result |
|---|---|
| `lobes`: brightness of a wide ribbon, light swept over the tilt, against an independent evaluation of the same model in GDScript | ratio 1.00 over the whole sweep (peak at tilt 8 to 15 degrees) |
| `rotate`: ribbon and light rotated together by 40 degrees | same values (strand direction from derivatives is right) |
| `thin`, 20 single strands (0.17 pixel wide): sum of brightness, without and with 1.2 pixel | 488 against 483 (99 %), noise between neighbouring pixels 0.21 against 0.07 |
| `thin`, 600 strands (dense, overlapping) | mean 0.510 against 0.502 (98 %), noise 0.70 against 0.21 |

Blend mode: normal alpha blending. Alpha hash lost 30 % brightness (the hash values of overlapping strands are related), alpha-to-coverage almost everything (all fragments of the same alpha level occupy the same samples). MSAA or TAA reduce the noise further.

## Old man (cloud, 1050x1320, front view)

At `hair_color` 0.64 the mean brightness of the beard area matches the Cycles reference (0.33 against 0.30, hair on the left 0.49 against 0.44); at 1.0 it was 2.2 times too bright. The hairs are closed strands instead of grey dots. What remains compared with Cycles: less contrast between individual strands (a minimum width of 1 pixel averages away the fineness) and sparser hair on top of the head (content).

## Limits

- GPU cost cannot be measured in the cloud (software rendering). The ribbons are triangles; a head has about 1.6 million hair vertices; with a minimum width the number of fragments grows (overdraw), with alpha blending without depth writing.
- Own shadows of the strands (deep opacity) are not built: only `shadow_leak` and `root_darkening` as an approximation.
- The path tracer sees only the albedo, not the strand model.
- Forward+, Mobile and Compatibility give the same values for `lobes` (ratio 0.98 to 1.00 to the model).
