# DFG table with height-correlated occlusion

Part of the review of materials, shadows and reflections (ranking: `MATERIAL_CHECKS.md`, item 6).

Project setting `rendering/reflections/specular_dfg/height_correlated`. Default **off**, in new projects **on**. The table exists only in Forward+. Mobile and Compatibility have no table: there the setting changes only the energy compensation of multiple scattering for **direct** light (PR 155), and only when `multiscatter_specular/enabled` is on. Indirect reflections (Lazarov approximation) stay the same, and without `multiscatter_specular` nothing changes there. This is intended; the test `tests/specular_dfg` therefore shows no difference in Mobile and Compatibility, but `tests/multiscatter_specular -- --light` with `multiscatter_specular/enabled=true` does (Mobile 0.971 against 0.961).

## Finding

`integrate_dfg.glsl` computes the table (DFG LUT) for indirect reflections and for the multiple-scattering compensation with the **uncorrelated** Schlick-GGX occlusion (`k = roughness² / 2`, Karis). **Direct** light, however, uses `V_GGX()` (Hammon), an approximation of the **height-correlated** Smith function. Both parts of the image thus compute with different BRDFs. The uncorrelated occlusion loses too much energy at grazing views and high roughness: the directional albedo E is up to 31 % smaller than with the height-correlated function (roughness 1.0 at NdotV 0.1: 0.56 against 0.76). Consequence: Fresnel rims on rough surfaces are too weak in indirect reflections, and the compensation `1 + f0 * (1/E - 1)` is too strong there.

## Fix

With the setting, `integrate_dfg.glsl` uses `G = 1 / (1 + Λ(NdotV) + Λ(NdotL))` (Heitz 2014) with the same importance sampling and the same table size. Cost: none at run time; the table is computed once at start. The polynomial for the compensation in Mobile and Compatibility (`multiscatter_directional_albedo`) has a second coefficient set for this (fit to the new table, mean error of the compensation factor 1.1 %, worst case 5 %).

Note on the shader: `integrate_dfg.glsl` had no `#VERSION_DEFINES` line, so no define from C++ took effect. The line has been added.

## Measurement

`tests/specular_dfg`: black dielectric surfaces (f0 = 0.04) under a constant sky 0.5, tilted to NdotV 1.0 / 0.5 / 0.2 / 0.1, roughness 0.3 to 1.0, Forward+ (lavapipe). Mean brightness (linear), camera far away, because the shader forms the view vector from the position even in orthogonal projection:

| Roughness | Setting | 1.0 | 0.5 | 0.2 | 0.1 |
|---|---|---|---|---|---|
| 0.3 | off | 0.0194 | 0.0307 | 0.0953 | 0.1221 |
| 0.3 | on | 0.0194 | 0.0343 | 0.1195 | 0.1651 |
| 0.5 | off | 0.0176 | 0.0235 | 0.0482 | 0.0595 |
| 0.5 | on | 0.0185 | 0.0273 | 0.0630 | 0.0823 |
| 0.8 | off | 0.0110 | 0.0137 | 0.0222 | 0.0273 |
| 0.8 | on | 0.0110 | 0.0160 | 0.0284 | 0.0382 |
| 1.0 | off | 0.0065 | 0.0097 | 0.0152 | 0.0185 |
| 1.0 | on | 0.0065 | 0.0110 | 0.0203 | 0.0273 |

The values agree with a calculation from the table (Python, same sampling, bilinear lookup) to about 3 %, with and without the setting. At a perpendicular view almost nothing changes; at a grazing view the reflection rises by up to 48 %.

Direct light (`tests/multiscatter_specular --light`, sun, mean brightness of the spheres at roughness 0.1 to 1.0): with the setting Forward+ 0.051 … 0.959 (at 1.0), Mobile 0.050 … 0.961, Compat 0.030 … 0.961. Without: Forward+ 0.973, Mobile 0.971, Compat 0.972 at roughness 1.0. Mobile and Compat follow Forward+ in both cases to within about 1 %.

## Limits

- The image changes: Fresnel rims on rough surfaces get brighter. Hence a setting, off in old projects.
- Indirect reflection in Mobile and Compatibility still uses the Lazarov approximation, not the table.
- The Compat sphere at roughness 0.1 is darker in the direct-light test (0.030 against 0.051); that is independent of this setting.

## Checklist for a PC

`godot --path tests/specular_dfg -- --out=image.png` with `height_correlated` `false` and `true` (line in `project.godot`): numbers as in the table. Also look at a rough metal or plastic surface at a grazing view; the rims should be brighter but not blown out.
