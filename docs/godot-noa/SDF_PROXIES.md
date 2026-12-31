# SDF proxies: moving objects in distant shadows

The distant shadows (see `BILDQUALITAET.md`, building block 1) read the static SDFGI distance field. Moving objects (characters, vehicles) are not in it and therefore cast no shadow at a distance. The **`SDFShadowProxy3D`** node closes this gap: it describes the object by a simple shape (box, sphere or capsule) that the shader evaluates together with the field.

This is stage 3a of the bridge to BBLight. Stage 3b (mesh distance fields) is a separate, later step.

## Usage

1. Add an `SDFShadowProxy3D` as a child of the moving node.
2. Choose `shape` (capsule is the default), set `radius`/`height` or `box_size`.
3. Done. The node follows its parent; scale is taken into account (round shapes use the mean).

Switching off:

- per node: `enabled = false` or hide the node,
- for the whole project: `rendering/lights_and_shadows/sdf_far_shadows/use_proxies = false`,
- in the build: without the module (`module_sdf_proxies_enabled=no`) there is neither node nor cost.

Without proxies nothing changes from the previous behaviour (the buffer then holds zero entries and the shader skips the loop).

## How it works

- `servers/rendering/sdf_proxy_registry.{h,cpp}`: a server singleton, up to 32 proxies (`MAX_PROXIES`), handle API `create/update/free`. The module writes into it, the renderer reads.
- `RenderForwardClustered::_update_sdf_proxy_buffer`: per frame, only when distant shadows are active. With more than 32 proxies, those nearest the camera count. Each shape is uploaded as an inverse affine matrix relative to the camera (SSBO `set 1, binding 40`).
- `scene_forward_clustered_inc.glsl`: `sdf_proxy_distance()` returns the **signed distance in metres** (negative inside). `sdfgi_far_shadow()` takes per step the minimum of field and proxies. The proxy distance is exact, so there is no two-sample rule for it.
- Self-shadowing: proxies closer than 0.5 m + a pixel cell to the shaded point are excluded for that pixel (per-pixel mask), otherwise every object would cast a shadow on itself and on the ground below it.

## Interface for BBLight (`scene_sdf`)

Value in metres in the y_mult-scaled space, signed for proxies. The function `sdf_proxy_distance(i, p)` is the basis; a common `scene_sdf(p)` comes once BBLight needs it (its own binding in the GI compute pass).

## Test

`tests/sdf_proxies` (arguments `--proxy=on|off`, `--far=on|off`, `--shape=capsule|box|sphere`, `--shadowmax`, `--cam=high`, `--move`, `--proxies=off`). Measured under lavapipe (camera from above, shadow pixels against floor):

| Run | Shadow pixels at the capsule |
|---|---|
| without proxy | 0 |
| with proxy | 1220 |
| reference (real shadow map, 900 m) | 594 |
| with proxy, setting `use_proxies` off | same image as without proxy |

Box and sphere behave the same (1515/926 and 1194/684 against the reference). With `--move` the shadow moves along (30 pixels over 30 m).

The proxy shadow is about twice as wide as the reference, because the softness of the distant shadows (default 2°) and the simple shape combine; the position is right.

Not checked (PC only): real GPU, frame time, Mobile/Compatibility (not affected, Forward+ only), VR.
