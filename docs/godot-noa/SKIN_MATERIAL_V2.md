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
