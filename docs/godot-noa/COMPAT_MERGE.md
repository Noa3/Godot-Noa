# Compatibility: drawing identical objects with one call

The Compatibility renderer (OpenGL) draws every object with its own draw call and writes about 40 shader values (transform, light indices, ...) beforehand. With many identical objects (trees, crates, lanterns) this is the main CPU load. Forward+ and Mobile already merge such objects (Mobile since PR 169).

Default: **off** (`rendering/limits/opengl/merge_identical_instances`, needs a restart). Existing projects look exactly as before.

## What is merged

Consecutive elements of the sorted draw list that are the same in everything except the transform: same mesh (surface, LOD), same material and shader, same flags (e.g. non-uniform scale), same mirroring, same layer mask, same light indices (omni, spot, area). The transforms go into a buffer in the format of a MultiMesh (3 rows of 4 values), the shader uses the existing instancing variant, and `WORLD_TRANSFORM` is the identity matrix. This applies to the colour, depth, transparency and shadow passes.

Always drawn individually: objects with a skeleton or blend shapes, lightmap captures (SH probes), reflection probes, decals, shadow-casting point lights (own passes), MultiMesh and particles, the motion-vector pass, and materials whose shader reads `MODEL_MATRIX`, `MODEL_NORMAL_MATRIX`, `NODE_POSITION_WORLD`, `NODE_POSITION_VIEW` or `INSTANCE_ID` (the fragment program does not know the instance data, and `INSTANCE_ID` would change). At most 4096 objects per call.

Code: `drivers/gles3/rasterizer_scene_gles3.cpp` (`_render_list_template`, `_can_merge_instance`, `_instances_can_merge`), shader flag `uses_object_data` in `drivers/gles3/storage/material_storage.cpp`. Shader: `drivers/gles3/shaders/scene.glsl` (only the variants with lightmap, see below).

## Objects with a lightmap

Objects with a baked lightmap are merged in the colour pass if they use the same lightmap (the same LightmapGI instance, i.e. texture and settings). Slice and UV rectangle differ per object and travel as instance data: the instance buffer then has 16 instead of 12 values per object, and the four rectangle values carry 3 bits each of the slice in their lowest three mantissa bits (12 bits, up to 4095). The vertex shader passes slice and rectangle to the fragment program as flat values (otherwise they are uniforms; single objects still set the uniforms). If a rectangle does not fit losslessly (low bits not zero, for example with atlas sizes that are not a power of two) or the slice is larger than 4095, the object is drawn individually, so the image stays exact. Scenes without a lightmap are not affected (same buffer size, shader varyings exist only in lightmap variants).

Because the sort key does not contain the lightmap, elements with the same key are grouped by lightmap after sorting (stable, only if the scene has lightmaps and merging is on); otherwise the cull order would cut the runs. This changes only the order among equal keys (as with the radix sort, PR 554).

Measured (`tests/lightmap_batching`, 1300 objects, software OpenGL, off -> on, image pixel-identical, lightmap slice per object in a different colour): one lightmap 1300 -> 34, 5 lightmap textures 1300 -> 170, 20 (one per room) 1300 -> 587, no lightmap 1300 -> 34. With one lightmap texture per object it stays at 1300 (different textures). A single pixel in the "one texture per object" case differs because of the changed order among equal keys.

## Measured (software OpenGL, llvmpipe, 1280 x 720)

Draw calls per frame (main / shadow), off -> on:

| Scene | Main | Shadow |
|---|---|---|
| 2000 objects, 4 meshes, 8 materials | 1356 -> 78 | 1603 -> 277 |
| 2000 identical objects | 1355 -> 3 | 1606 -> 10 |
| 500 objects + 50 lights | 498 -> 142 | 545 -> 213 |
| mixed scene (400 objects) | 506 -> 469 | 378 -> 337 |
| 1500 crates, sun with 4 cascades, non-uniformly scaled | | 519 -> 10 |

Images with "on" and "off" are **pixel-identical** in all checked scenes (largest difference 0): many_meshes, same_mesh, lights, mixed, moving (all moving), transparent, shadow_lights and the sun scene from `tests/far_shadow_reuse`.

CPU time: on software OpenGL rasterisation counts too, so the times there are not meaningful. The time per call on real hardware (driver) is still missing and is the real gain.

## Checking

```
godot --rendering-method gl_compatibility --path tests/renderer_budget -- --scenario=many_meshes --count=2000 --out=/tmp/off.png
# repeat with limits/opengl/merge_identical_instances=true in project.godot ([rendering]), compare the images
```

## Short runs and buffers

An early PC test (RTX 5090, 40 coloured lights) was slower with merging (CPU 3.70 against 2.56 ms): many short runs, and each run created its own buffer (`glBufferData`) and switched to the shader's instancing variant and back. Now:

- Before the first draw call of a pass, the transforms of all mergeable objects are written into **one** buffer (in element order, one `glBufferData`), and after that only drawing happens: a run is a range of this buffer (attribute pointers with a byte offset). So the buffer is never written between draw calls while earlier calls still read it (driver wait or internal copy, especially in WebGL).
- Runs shorter than `rendering/limits/opengl/merge_min_run_length` (default 4, 2 to 64) are drawn individually. The value 4 is an estimate; compare 2, 4 and 8 on a PC (`override.cfg`).
- Test: `tests/renderer_budget --scenario=lights --count=40`. Cloud (count only): calls off 536, on with length 4: 536, with length 2: 409; images pixel-identical in all scenes.

## Open

- Time on a real GPU and on phone/web (WebGL 2 uses the same path).
- Objects whose light indices differ form separate runs; a sort key that includes the lights would give more runs.
- Reflection probes and decals could be supported with instance data.
