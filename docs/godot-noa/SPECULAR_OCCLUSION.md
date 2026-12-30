# Specular occlusion relative to the environment

Part of the review of materials, shadows and reflections (ranking: `MATERIAL_CHECKS.md`, item 3).

Project setting `rendering/reflections/specular_occlusion/relative_to_environment`. Default **off**, in new projects **on**. Applies in Forward+, Mobile and Compatibility when no bent normal map is used.

## Finding

Without a bent normal map, Godot dims indirect reflections with the **absolute brightness of the ambient light** (`min(luminance * 8, 1)`). But the ambient light is also an artist's control (`ambient_light_energy`, colour), not only a measure of how much sky a point sees. When it drops below about 0.125, the reflections vanish although nothing is occluded: at energy 0.03, 23 % of the reflection remains in Forward+, at 0.01 still 8 %, in Mobile and Compatibility almost nothing. With an ambient occlusion texture the occlusion is applied twice (AO darkens the ambient light, and its brightness then darkens the reflection again).

## Fix

With the setting, the brightness of the ambient light is divided by the brightness of the **unoccluded ambient light of the environment** (before GI, probes and AO). The occlusion is then the fraction of the ambient light that arrives: 1 without AO, the AO value with AO, smaller in GI areas that are darker than the sky. The old result is the lower bound (`max(old, relative)`), so nothing gets darker than before. With ambient brightness below 0.001 (no environment) and with lightmaps, the old method stays. No extra texture lookup.

## Measurement

`tests/specular_occlusion`: black dielectric spheres (specular only) under a constant sky of 0.5, `ambient_light_energy` 1 / 0.3 / 0.1 / 0.03 / 0.01. Mean sphere brightness (linear); the reflection should not depend on the energy:

| Renderer | Setting | 1.0 | 0.3 | 0.1 | 0.03 | 0.01 |
|---|---|---|---|---|---|---|
| Forward+ | off | 0.0221 | 0.0205 | 0.0163 | 0.0050 | 0.0017 |
| Forward+ | on | 0.0221 | 0.0205 | 0.0200 | 0.0203 | 0.0217 |
| Mobile | off | 0.0209 | 0.0193 | 0.0149 | 0.0042 | 0.0003 |
| Mobile | on | 0.0209 | 0.0193 | 0.0188 | 0.0192 | 0.0205 |
| Compat | off | 0.0095 | 0.0088 | 0.0069 | 0.0020 | 0.0001 |
| Compat | on | 0.0095 | 0.0088 | 0.0085 | 0.0087 | 0.0093 |

With an AO texture of 0.05 (`--ao=0.05`) the occlusion is kept and no longer depends on the energy: Forward+ off 0.0091 / 0.0025 / 0.0009 / 0.0003 / 0.0000, on 0.0091 / 0.0084 / 0.0082 / 0.0084 / 0.0089 (without AO 0.0221). Mobile and Compat behave the same.

## Limits

- GI areas without AO (interiors with SDFGI) are occluded as before as long as the GI is darker than the sky; if the sky itself is almost black (night), there is no reflection that could leak either.
- Not measured: frame time (one more scalar, one division) and interiors with SDFGI/VoxelGI.

## Checklist for a PC

`godot --path tests/specular_occlusion -- --out=image.png` with the setting `false` and `true` (a line in `project.godot`), each in Forward+, Mobile and Compatibility. Expected: `SPECOCC relative=true` nearly the same numbers at all energies, `relative=false` falls off. With `--ao=0.05` the numbers stay small. Also look at a scene with an interior and SDFGI: reflections of the sky must not leak into the room.
