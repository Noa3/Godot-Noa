# SkinMaterial v2

Extra layers for `SkinMaterial` (module `material_types`). Every layer is off by default (strength 0, or no texture),
so existing materials render exactly as before and the shader does not pay for what is unused (the branches test uniforms).
Found while building the old-man benchmark (`tools/godot-noa/old_man`), where a plain skin looked like foil: even sheen,
one pore pattern everywhere, relief that reads as bark, wrinkles filled with dark painted colour.

## Layers

| Group | Parameters | What it does |
|---|---|---|
| `pores` | `detail_normal_nose`, `detail_normal_forehead`, `detail_region`, `use_detail_regions` | Three pore tiles blended by a region texture (R nose, G forehead, B rest, in the UV layout of the head): round sparse pores on cheeks, large open pores without ridges on the nose, fine crossing lines on the forehead. |
| `pores` | `micro_strength` | Third relief scale: the pore tile again, rotated and 3.7 times finer. Together with the normal map (wrinkles) and the pore tile this gives wrinkles, pores and micro detail. |
| `specular_lobes` | `roughness_texture`, `roughness_texture_weight` | Roughness per region from a texture (oily nose and forehead, drier cheeks). |
| `specular_lobes` | `oil_strength`, `oil_roughness`, `oil_pore_breakup` | Second, narrow lobe (the engine's clear-coat lobe) for the oily film. It is strongest where the roughness texture says the skin is smooth and is broken up by the pore normals, so there is no even sheen. |
| `veins` | `vein_texture`, `vein_strength`, `vein_color`, `vein_relief`, `vein_smoothing`, `capillary_strength` | R of the texture = veins, G = capillaries. Veins absorb red (a cool shade that the subsurface blur softens), lift the surface slightly and make it smoother, so they catch light differently. Capillaries redden. Use a blurred mask, not thin lines. |
| `subsurface` | `sss_mask` (existing) | Now also scales the thickness used for transmittance: a mask of 0.5 gives 75 % of `light_distance_cm`. Paint ears, nostrils and lips white (wide, red scattering), cheeks and forehead grey. |

## Notes

* No new engine code, only the shader of the preset. Forward+ uses all layers. Mobile and Compatibility skip the
  transmittance lines as before; the clear-coat lobe works there too.
* Path tracing: the preset's custom hit shader must mirror the same inputs (`CLEARCOAT`, `CLEARCOAT_ROUGHNESS`, region
  blending of the pore normals, `ALBEDO` tint from the vein texture). Until then path-traced skin shows the base layers only.
* Raised veins use a finite difference of the vein mask (3 texels), so the mask should be blurred.
* Test and example assets: `tools/godot-noa/old_man` (`--skin=noa`, options `--oil --veins --caps --micro --detail`).
* The pore tiles tile over the mesh UV and ignore `uv_scale`, exactly as before this change (a version of the shader used the scaled UV by mistake).

## Which layer changes what (for other renderers that mirror the material)

| Parameter | Affects |
|---|---|
| `albedo`, `albedo_texture`, `ao_texture`, `ao_tint` | colour (unchanged) |
| `vein_texture` R + `vein_strength` + `vein_color` | colour (multiplies albedo; absorbs red) |
| `vein_texture` G + `capillary_strength` | colour (multiplies albedo by 1/0.62/0.62) |
| `vein_relief`, `micro_strength`, `detail_*`, `detail_region` | normal only |
| `roughness_texture`, `roughness_texture_weight`, `vein_smoothing` | roughness only |
| `oil_*` | second specular lobe (clear coat) |
| `sss_mask`, `sss_strength`, `light_distance_cm` | scattering / transmittance |

## Test

`tests/skin_v2` renders one sphere per layer and prints `SKIN layer=... mean=r/g/b peak=... hf=...` (`peak` = brightest pixel, `hf` = high-pass contrast of the relief). Options `--layer=<name> --uv_scale --out`.
Cloud (software GPU, Forward+; Mobile and Compatibility give the same ratios):

| Layer | mean R/G/B | peak | hf |
|---|---|---|---|
| base | 0.257 / 0.130 / 0.091 | 0.716 | 0.017 |
| pores | 0.234 / 0.119 / 0.083 | 0.743 | 0.072 |
| micro | 0.234 / 0.119 / 0.083 | 0.738 | 0.075 |
| regions | 0.235 / 0.119 / 0.083 | 0.743 | 0.074 |
| oil | 0.220 / 0.111 / 0.077 | 1.000 | 0.072 |
| veins (stripe over the front) | 0.146 / 0.086 / 0.065 | 0.711 | 0.016 |
| capillaries | 0.257 / 0.114 / 0.080 | 0.716 | 0.017 |

A material with every v2 setting at its default renders pixel-identical to the version before this change (compared with the previous binary, `uv_scale` 1 and 2.5).

## What it does not do

Measured on the old-man benchmark (cloud, Forward+, portrait light): screen-space subsurface scattering plus transmittance changes the mean skin brightness by about 1 % and lowers the contrast of fine relief by 4 to 20 %. So scattering is not what lifts the shadow side; that came from the light setup and the Filmic tonemapper. The waxy look comes from the missing layers above (one pore pattern, even sheen).
