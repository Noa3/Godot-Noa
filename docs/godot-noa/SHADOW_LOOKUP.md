# Reading shadow maps in spatial shaders

Volume shaders (fog zones, light beams) need a light's shadow at **any point** in space, not only on a surface. Six small functions in `fragment()` of spatial shaders provide this (also usable in your own helper functions). They read only what the renderer has already uploaded; the shadow pass and atlas management stay unchanged.

| Function | Returns |
|---|---|
| `int shadow_find_directional(vec3 to_light)` | Index of the directional light whose direction to the light comes closest to the given one (at least cos 0.99), otherwise -1 |
| `int shadow_find_omni(vec3 position)` | Index of the omni light nearest to `position` (at most 0.5 m), otherwise -1 |
| `int shadow_find_spot(vec3 position)` | The same for spot lights |
| `float shadow_directional(int light, vec3 position)` | 0 = in shadow, 1 = lit |
| `float shadow_omni(int light, vec3 position)` | the same |
| `float shadow_spot(int light, vec3 position)` | the same |

All positions and directions are in **view space** (the space of `VERTEX` in `fragment()`). A light without shadow, an index of -1 or a scene without shadows gives 1.0. The search runs once per pixel (a loop over this frame's lights); the per-step query is a single shadow-map read.

## How

- Shared code in `servers/rendering/renderer_rd/shaders/scene_forward_shadow_probe_inc.glsl`, included before `#GLOBALS` in the fragment part of Forward+ (`scene_forward_clustered.glsl`) and Mobile (`scene_forward_mobile.glsl`). The code lies outside the lighting includes, so it also works in `unshaded` shaders.
- Sun: the splits, matrices, bias and fade that the light instance supplied for this frame (`shadow_split_offsets`, `shadow_matrix1..4`, `shadow_bias`, `fade_from/to`). Nothing is computed itself, so it is also correct when distant splits are updated in a staggered way.
- Omni (dual paraboloid) and spot: the light's `shadow_matrix`, `atlas_rect`, `shadow_bias`, `inv_radius`; a depth comparison without blur.
- The number of omni and spot lights is now in the previously unused padding field of the scene data (`light_counts`, omni in the low half, spot in the high half).
- Names in the compiler: `shader_types.cpp` (stage functions of `fragment`) and `renames` in the two scene shaders.

## Limits

- Forward+ and Mobile only. In Compatibility the functions do not exist (a shader must use them behind `#if CURRENT_RENDERER != RENDERER_COMPATIBILITY` and do something else there).
- A light that is not in this frame's light lists (out of view, upper limit) is not found (-1, i.e. unshadowed).
- Hard shadows, no soft edge and no penumbra. That is enough for fog; for surfaces there is the normal lighting.
