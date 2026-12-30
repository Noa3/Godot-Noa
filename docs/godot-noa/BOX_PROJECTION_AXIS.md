# Box projection: reflection exactly along an axis

## Bug

The box projection of the reflection probe (`reflection_process` in `scene_forward_lights_inc.glsl`, Forward+ and Mobile; `scene.glsl`, Compatibility) computes the distances to the box faces with `(± box_extents - local_pos) / nrdir`. If the direction has a component that is exactly 0, the result is `±inf`. The face selection (`mix(rbmin, rbmax, greaterThan(nrdir, 0))`) takes `rbmin` for +0 and therefore `-inf`; `fa = min(...)` becomes `-inf`, and `local_pos + nrdir * fa` is `0 * -inf = NaN`. The result then depends on the hardware (cloud software renderer: a uniform 0.19; RTX 3080: ceiling brightness 0.093).

Exactly such a direction arises at roughness 1.0 (the reflection direction is fully mixed toward the normal) on a flat floor, at roughness 0 with a perpendicular view, and wherever the normal or the reflection is axis-parallel. Roughness 1.0 is the default, so this was the most common case.

## Evidence

`tests/probe_roughness` noticed it: a PC at roughness 0.9 to 0.995 agreed with the cloud; only exactly 1.0 deviated (always and once; `--nobox` is flat). After the fix, 0.9999 and 1.0 give the same picture:

| Forward+ (software Vulkan) | Roughness 0.9999 | Roughness 1.0 |
|---|---|---|
| before | 0.495 / 0.218 / 0.097 / 0.144 | 0.191 everywhere |
| after | 0.495 / 0.218 / 0.097 / 0.144 | 0.495 / 0.218 / 0.097 / 0.144 |

Mobile (software Vulkan): before 0.190 everywhere at 0.9999 and 1.0, after 0.496 / 0.216 / 0.095 / 0.141 at both.

## Fix

Components of `nrdir` whose magnitude is below 1e-6 are set to +1e-6. Then `rbmax` is very large and positive (the box face in this direction is never hit), and the smallest axis decides. This applies in all three renderers and for the clearcoat branch. Images change only where NaN or a random value came out before; no setting is needed for it.

## Checking

```
godot --path tests/probe_roughness --rendering-method forward_plus -- --rough=0.9999,1.0 --raw
```
The line `PROBE axis_aligned max_diff=… ok` must appear (`FAIL` for a difference over 0.02). Then `--rough=0.3,0.6,1.0`: at roughness 1.0 the value now depends on the position (Forward+ in the cloud 0.495 / 0.218 / 0.097 / 0.144 instead of 0.191 everywhere).
