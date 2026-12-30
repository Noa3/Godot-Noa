# Detail normal maps

Part of the review of materials, shadows and reflections (ranking: `MATERIAL_CHECKS.md`, item 5).

Project setting `rendering/textures/detail_normal/whiteout_blend`. Default **off**, in new projects **on**. Applies to `StandardMaterial3D`/`ORMMaterial3D` with the detail layer and a normal map enabled.

## Finding

The detail layer of `BaseMaterial3D` computes `mix(NORMAL_MAP, detail_normal, detail_albedo.a)`. Where the detail albedo covers (alpha 1, also without a mask), the detail normal map **replaces** the base normal map. The coarse shape of the base is lost there, and a flat detail normal map erases the base completely. Unity (Detail Normal Map) and common PBR pipelines, in contrast, lay the detail on top of the base.

## Fix

With the setting, the detail normal is laid on the base by whiteout blend (a public technique, Ben Golus 2017): `normalize(vec3(n_base.xy + n_detail.xy, n_base.z * n_detail.z))`. The alpha of the detail albedo and the detail mask still control how strongly the combined normal applies compared to the base. No extra texture lookup, a few ALU instructions.

## Measurement

`tests/detail_normal`: a square with a coarse base bump map (2 waves) and a fine detail bump map (12 waves) against a reference that adds both height fields. RMS of the pixel difference (linear, Forward+, lavapipe):

| Case | Off (old) | On (new) |
|---|---|---|
| Base + detail | 0.156 | 0.031 |
| Detail only (base flat) | 0.031 | 0.032 |
| Base only (detail flat) | 0.161 | 0.020 |

Base only without a detail normal as a comparison: 0.034. The combination is thus as close to the reference as either layer alone.

## Checklist for a PC

`godot --path tests/detail_normal -- --out=image.png` with the setting `false` and `true` (a line in `project.godot`). Expected: `DETAIL whiteout=true rms=` about 0.03 and clearly smaller than `base_only=`. With `--detail-only` and `--base-only` you get the rows of the table. Mobile and Compatibility use the same generated material shader.
