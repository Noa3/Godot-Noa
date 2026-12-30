# Small object culling: skip what is smaller than a pixel or two

An object that covers less than one or two pixels on screen makes no visible difference, but it still costs CPU time
(culling, sorting, draw call) and GPU time (and shadow passes). With the project setting

```
rendering/limits/small_object_culling/min_pixels   (float, default 0 = off)
```

meshes and multimeshes whose bounding sphere is smaller than that many **screen** pixels are not drawn. It is checked every
frame, so a game can change it while running (for example from a quality menu).

## How it decides

- **Size** = diameter of the bounding sphere (half the diagonal of the object's AABB, so `custom_aabb` counts) in pixels:
  `radius * projection_y_scale * viewport_height / depth`. Orthogonal cameras use the same without the depth. Each camera and
  viewport is judged on its own, so a scope or zoom camera (narrow field of view), a split screen and a SubViewport each get the
  right answer. The limit is in screen pixels: with `Viewport.scaling_3d_scale` 0.5 the same objects are skipped as at 1.0.
- **No flicker:** an object that was hidden must grow by 25 % before it is drawn again.
- **Done in the existing culling pass** (one multiply and compare per mesh instance that already passed the frustum test).
- **Shadows:** `rendering/limits/small_object_culling/shadows` (default on) also leaves objects out of the *directional light*
  shadow maps when their bounding sphere is smaller than `min_pixels` texels of that cascade (their shadow would not show). This
  is judged separately from the camera picture. Omni and spot light shadows are not changed.
- **Not touched:** lights, particles, decals, reflection probes (and the views rendered for them), VR (two views), fog volumes,
  anything with `ignore_all_culling`, meshes without any extent (a mesh of points).
- **MultiMesh** is judged as a whole group (its AABB), never per instance: a forest of tiny trees that is large as a whole stays.
- **Exceptions you set:** `GeometryInstance3D.ignore_small_object_culling` (also `RenderingServer.INSTANCE_FLAG_IGNORE_SMALL_OBJECT_CULLING`).
  Use it for things that stay visible when tiny: bright emissive objects (lamps, stars, tracers), shaders or materials that keep an
  object's size on screen, anything the player must spot from far. `Sprite3D` and `Label3D` with `fixed_size` are exempt
  automatically. `VisibleOnScreenNotifier3D` is not a mesh and is not affected, so visibility signals keep working.

## What master already had (and what this is not)

- `visibility_range_*` on GeometryInstance3D: a distance per object, set by hand. This is automatic and uses size, not distance.
- Mesh LOD (`mesh_lod_threshold`): picks a cheaper mesh, but the object is still drawn. BBMesh does pixel-error LOD per triangle
  cluster inside one object. Neither removes a whole object that is below one pixel.
- `Camera3D.far`: a plain distance cut-off; see `CAMERA_RANGE.md` (PR 840).

## Measurements

Cloud, release template, software Vulkan/GL (so milliseconds are only good for comparing runs, not for a real GPU), scene
`tests/small_object_culling` with `tools/godot-noa/small_object_cull_bench.sh`: 20 000 boxes and spheres from 0.3 m to 12 m,
random over +-10 km, lit by a sun, fov 75, camera 2 m above the ground, 1080p limits.

Objects drawn (sun shadows off), and relative frame time in the CPU-bound test (Forward+ / Mobile / Compatibility):

| far | off | 1 px | 2 px |
|---|---|---|---|
| 4 km | 1054 (100 %) | 534 (-49 %), 67 / 69 / 74 % time | 321 (-70 %), 49 / 52 / 48 % time |
| 20 km | 6328 (100 %) | 1568 (-75 %), 36 / 35 / 40 % time | 478 (-92 %), 14 / 14 / 18 % time |

Picture difference (any channel by more than 16/255), 1920x1080, far 4 km: **1 px: 40 of 2 073 600 pixels (0.002 %)**,
**2 px: 152 pixels (0.007 %)**, identical in all three renderers; at far 20 km 2 px: 409 pixels (0.02 %). With sun shadows on
(shadow distance 4 km) the numbers above include the shadow change. The changed pixels are single dots of objects at the
horizon (one to two pixels wide).

Other checks (all as expected):

- Small level, 2000 objects within +-100 m: drawn 1671 -> 1630 (1 px) -> 1428 (2 px), **0 pixels differ**. Little to gain, nothing lost.
- Sun shadow pass at 2 px (640x360, 4 km): 1129 -> 281 objects drawn with `shadows` on.
- `ignore_small_object_culling` on every object: same count and picture as off. A fixed-size `Label3D` stays at any limit.
- Scope camera (fov 10): 132 objects drawn off, 131 at 1 px, 117 at 2 px, no picture difference (objects get big again).
- `scaling_3d_scale` 0.5 at the same screen limit: same objects as at 1.0 (534 / 534).
- 20 000 objects close to the camera, none culled: 1020 ms vs 1015 ms median with the setting on, within noise (no visible overhead).
- A multimesh with a custom AABB over the whole map is never culled (judged as a whole).

## Recommendation

- Existing projects: off (default 0), the picture changes slightly.
- New 3D projects: the two 3D templates (`3d_light`, `3d_high`) now set `1.0`. At 1 px nothing but horizon dots changed in the
  test and it removed half of the objects at 4 km and three quarters at 20 km. Go to 2 px for very large worlds or weak hardware.
  Small levels gain little (2 to 14 %), so it does no harm there. Raise `Camera3D.far` for big worlds together with it: far only
  culls by distance, this culls by size.
- Mark lamps, stars, tracers and other things that must stay visible with `ignore_small_object_culling`.
- Not covered: omni/spot shadows, VR, real GPU/phone timing.
