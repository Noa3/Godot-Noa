# Reflection probes: box projection and roughness

Finding from [MATERIAL_CHECKS.md](MATERIAL_CHECKS.md), item 9: a reflection probe with box projection applies the projection equally at every roughness, so rough surfaces would get a sharp parallax correction and blurred reflections would "swim". The proposal was to blend the projection towards the unprojected direction as roughness rises.

**Result: not confirmed, no shader change.** The measurement shows that box projection is needed at every roughness and that the proposed change would make the image worse.

## Test setup

`tests/probe_roughness`: a room of 9.8 × 5.8 × 9.8 m with a box probe, a bright wall on the left (1.0), ceiling and back wall dark (0.1), right and front open (sky 0.2). A metal strip lies on the floor of the room and the camera looks at it from outside. For seven positions along the floor and several roughness values, the image is compared with a Monte Carlo reference: the GGX lobe at the point is sampled (weighted by N·L), each ray is traced against the room, and the radiance of the wall it hits is summed. Both sides are normalised by the same room with all-white walls, so the specular-term factor cancels. The output is the mean absolute difference `err` (0 = equal).

```
RM=forward_plus RD=vulkan  godot --path tests/probe_roughness --rendering-method forward_plus -- --frames=10
                                                                   (--nobox turns box projection off, --rough=0.1,0.3,... picks the roughness values)
```

## Measured (software Vulkan, lavapipe, roughness 0.1 / 0.3 / 0.6 / 0.8 / 1.0)

| Variant | Forward+ total `err` | Mobile total `err` |
|---|---|---|
| Box projection, as now | **0.094** | **0.115** |
| without box projection (= fully blended to the unprojected direction) | 0.335 | 0.316 |

Forward+ single values with projection: roughness 0.1 → 0.063, 0.3 → 0.040, 0.6 → 0.075, 0.8 → 0.090, 1.0 → 0.199. Without projection the error is between 0.27 and 0.45 at every roughness. Blending with roughness lies between the two columns, so it is never better than the projection.

Two more variants tried in Forward+ and dropped:

- **Blur by distance:** scale the roughness the probe is read with by `sqrt(distance surface→wall / distance probe centre→wall)` (the width of the lobe on the wall is proportional to the distance from the surface, that of the cube map to the distance from the centre). Total error 0.149 instead of 0.105 (standard roughness 0.3 / 0.6 / 1.0). The GGX lobe has long tails that also hit other walls, and these vanish with a sharp wall lookup.
- **Blur everything more** (roughness × 1.3): 0.108 instead of 0.105, so no gain. The remaining error does not come from blur.

## What remains

At roughness near 1.0 the probe no longer gives any difference between positions (the value is 0.19 everywhere, the reference goes from 0.65 at the bright wall to 0.26 far from it). The coarsest cube-map level is filtered from the probe centre and does not contain proximity to the wall. This is a limit of cube maps, not an error of the projection, and cannot be fixed by changing the lookup (that would need per-position data such as light maps or SDFGI).

Mobile is above Forward+ at small roughness in dark areas (roughness 0.3, x = −2: 0.40 against 0.24, reference 0.21). The cause was not investigated; box projection is not it (it is the same calculation in both renderers).

## Roughness 1.0: the coarsest level is almost pure ceiling

At roughness 1.0 the engine gives the same value over the whole floor (software Vulkan Forward+ 0.191, Mobile 0.190; PC with RTX 3080: 0.105), while the reference goes from 0.26 to 0.65. With `--dim=<value>` (brightness of ceiling and back wall in the second image; the left wall stays 1.0, the sky 0.2) one can show what the value consists of. Raw measurement (software Vulkan, Forward+, white image 0.815):

| `--dim` | Value, second image | Ratio |
|---|---|---|
| 0.1 | 0.156 | 0.191 |
| 0.5 | 0.451 | 0.553 |
| 1.0 | 0.815 | 1.000 |

The value is linear in `dim`: in software (software Vulkan) about 90 % of the result comes from ceiling and back wall, about 10 % from the left wall and the sky. On a real GPU (RTX 3080; `dim` 0.1 / 0.5 / 1.0 gives 0.105 / 0.501 / 1.000, raw 0.0931 / 0.4452 / 0.8879) practically nothing arrives from the bright side walls: the value is exactly the brightness of the ceiling.

**Note on how to read this:** a cosine lobe at the floor point would give only 41 to 59 % ceiling and back wall, but the probe filters from the *probe centre*, not at the floor point. The roughness 1.0 lobe lies around the box-projected direction upwards, and seen from the centre the ceiling is 2.9 m away. Monte Carlo (room 9.8 × 5.8 × 9.8 m, probe in the middle) gives 55 % (x = −4.5), 83 % (x = 0) and 57 % (x = 4) for ceiling plus back wall. The software result of about 90 % is close to what the filter should produce; only the GPU with almost 100 % is clearly above. The question is therefore not "narrower than cosine" but "why does the GPU filter less than the software". That is investigated in [REFLECTION_PROBE_FILTER.md](REFLECTION_PROBE_FILTER.md) with its own test (`tests/probe_filter`).

This is independent of box projection (constant with and without). The settings `sky_reflections/ggx_samples`, `texture_array_reflections` and `roughness_layers` do not change the value in the cloud. With `--once` (probe `UPDATE_ONCE`, i.e. importance sampling instead of the fast filter) the level gets wider in software: roughness 1.0 gives 0.421 instead of 0.191, total error 0.132 instead of 0.199.

## Pitfalls when building the measurement

- The probe fades out within `blend_distance` (default 1 m) towards the box faces (`pow(…, 2)`); a floor lying on the box face gets only about 1 % of the probe. The test sets `blend_distance` to 0.
- Walls must lie within capture range: the probe's far plane ends at the box face, and a wall exactly on it is cut off.
- With a pure black background a metal sphere in Forward+ showed no reflection of the probe, with dark grey it did (observed once, cause not investigated). That is why the sky is 0.2 in the test.
- `ReflectionProbe.cull_mask` (what the probe sees) and `reflection_mask` (what it lights) are separate.
- Colours in the material and background are sRGB, the calculation is linear. The test converts with `linear_to_srgb()`.
- Compatibility: the probe has no effect on the floor in this scene (value 0), so it was not measured there.
