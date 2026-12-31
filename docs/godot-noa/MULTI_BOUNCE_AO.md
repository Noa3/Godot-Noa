# Multi-bounce AO in Mobile and Compatibility

Part of the review of materials, shadows and reflections (ranking: `MATERIAL_CHECKS.md`, item 8).

No new setting: the existing `rendering/lights_and_shadows/multi_bounce_occlusion/enabled` (default off, on in new projects) now also applies in Mobile and Compatibility.

## Finding

Ambient occlusion makes bright surfaces too dark in corners, because the light that bounces several times between the walls is missing. Forward+ compensates with the approximation of Jimenez et al. (GTAO, albedo-dependent curve). Mobile and Compatibility only multiplied the ambient light by `ao`, and the setting had no effect there (the documentation said "Forward+ only"). Bright materials with an AO texture therefore looked too dark in corners in Mobile and Compatibility, and different from Forward+.

## Fix

The same formula as in Forward+, in the fragment shader of both renderers when the setting is on: `ambient_light *= max(ao, ((ao * a + b) * ao + c) * ao)` with `a`, `b`, `c` linear in the albedo. A few ALU instructions, no texture lookups. It acts on AO from material textures (`ao_enabled`); the environment's AO effects (SSAO) exist only in Forward+.

Consequence for existing projects: anyone who had enabled the setting in a Mobile or Compat project now sees brighter corners. The documentation says so.

## Measurement

`tests/multi_bounce_ao`: matte surfaces with an AO texture 0.3 under a constant sky 0.5, albedo (sRGB) 0.1 to 0.9. Mean brightness (linear):

| Renderer | Setting | 0.1 | 0.3 | 0.5 | 0.7 | 0.9 |
|---|---|---|---|---|---|---|
| Forward+ | off | 0.0015 | 0.0110 | 0.0319 | 0.0666 | 0.1195 |
| Forward+ | on | 0.0015 | 0.0110 | 0.0382 | 0.1022 | 0.2423 |
| Mobile | off | 0.0000 | 0.0097 | 0.0307 | 0.0666 | 0.1170 |
| Mobile | on | 0.0000 | 0.0097 | 0.0369 | 0.1022 | 0.2423 |
| Compat | off | 0.0006 | 0.0110 | 0.0319 | 0.0685 | 0.1170 |
| Compat | on | 0.0006 | 0.0110 | 0.0382 | 0.1022 | 0.2423 |

With the setting, Mobile and Compatibility agree with Forward+ for bright albedos (0.2423 at 0.9). Dark albedos change hardly at all, as in Forward+.

## Checklist for a PC

`godot --path tests/multi_bounce_ao --rendering-method mobile` (and `gl_compatibility`) with the setting `false` and `true` in `project.godot`: numbers as in the table. Look at a scene with a bright wall and an AO texture in a corner.
