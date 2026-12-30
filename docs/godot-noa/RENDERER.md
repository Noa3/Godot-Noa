# Renderer: review and improvement proposals

State: 4.9-dev, master of 2026-12-26. The code of Forward+, Mobile and Compatibility was read (culling through 2D), together with public sources on Unity, Unreal and Godot upstream. Measurements were taken with a test project (`tests/renderer_budget`).

Image quality (materials, shadows, reflections) does not belong here (see `MATERIAL_CHECKS.md`). This page is about structure, speed, the frame as a whole and the differences between the renderers.

## Summary

- **Do not rewrite.** Godot has two families: Forward+ and Mobile share a base (`RendererSceneRenderRD`, effects, environment, memory); Compatibility (OpenGL) is a separate implementation. A rebuild would hardly allow Godot updates any more, and the path tracer already sits in the same files as Forward+.
- **Largest measured difference:** Forward+ merges identical objects into one draw call; Mobile and Compatibility do not. With 2000 objects, 4 meshes and 8 materials there are 25 calls in Forward+ and about 1350 each in Mobile and Compatibility (shadow pass: 92 against about 1600). Mobile is fixed (see "First step"); Compatibility is the next gap.
- **Scattered renderer differences:** which feature works in which renderer is recorded only in about 40 individual warning texts in the code (`WARN_PRINT_ONCE_ED("... only available when using the Forward+ renderer")`). A central table is missing.
- **Duplicated code:** Forward+ and Mobile have 29 identically named functions of more than 12 lines each, on average 62 % identical (about 3000 lines). Merging would make every upstream update harder, so only observe (option I).
- **Frame time:** the cloud has only software Vulkan. The counts (objects, draw calls, triangles) are right; GPU times are not. For real times there is a ready script for a PC (below).

## Structure today

| Part | Lines (approx.) | Shared by |
|---|---|---|
| Culling, instance management (`renderer_scene_cull.cpp`) | 4700 | all three renderers |
| RD base, sky, effects, GI, fog (`renderer_rd/`, without the two renderers) | 17,500 | Forward+ and Mobile |
| Forward+ (`forward_clustered/`, without path tracer) | 7,400 | Forward+ only |
| Path tracer (`render_raytracing*`, `*_pt`, `scene_shader_raytracing`) | 10,000 | Forward+ only, fork |
| Mobile (`forward_mobile/`) | 4,700 | Mobile only |
| Compatibility (`drivers/gles3/`, with shaders) | 33,000 | Compatibility only |
| 2D: `renderer_canvas_cull.cpp` shared, drawing once each in RD (3400) and GLES3 (2900) | | |

One frame (3D): `RendererViewport::draw_viewports` → `RendererSceneCull::render_camera` (culling, assigning lights and probes, shadow lists) → the renderer's `_render_scene` (shadows, depth pre-pass or not, GI, opaque, sky, transparent, resolve) → shared post-processing (tonemapper, glow, DOF, resolution scaling) → compositor.

### Duplicated code (Forward+ against Mobile)

Comparison of identically named functions in `render_forward_clustered.cpp` and `render_forward_mobile.cpp` (line similarity):

| Function | Similarity |
|---|---|
| `_setup_lightmaps`, `_render_shadow_pass`, `_update_dirty_geometry_pipelines`, `_geometry_instance_update` | 95 to 97 % |
| `mesh_generate_pipelines`, `_render_uv2`, `_update_render_base_uniform_set`, `_render_shadow_append`, `_render_material` | 85 to 89 % |
| `_geometry_instance_add_surface_with_material`, `_render_particle_collider_heightfield` | 84 to 85 % |
| `_fill_instance_data`, `_render_list_template`, `_fill_render_list` | 68 to 73 % |
| `_setup_render_pass_uniform_set`, `_render_scene`, `_pre_opaque_render`, `_mesh_compile_pipelines_for_surface` | 28 to 51 % |

In the shader, Forward+ and Mobile share `scene_forward_lights_inc.glsl` (light, GGX) and the GI includes. Compatibility has `scene.glsl` with its own copy of the light and material formulas (11 identically named functions).

## What each renderer can do

From the warning and error texts in the code (`servers/rendering/storage`, `scene/`) and the sources; Forward+ = F+, Compatibility = Compat.

| Feature | F+ | Mobile | Compat |
|---|---|---|---|
| Lights per object | cluster (512 elements per view) | 8 per type, assigned on the CPU | 8 per object, 32 per frame |
| Merging identical objects | yes | **new, before: no** | no |
| SSAO | yes | no | yes |
| SSIL, SSR, subsurface scattering, volumetric fog, SDFGI | yes | no | no |
| VoxelGI | yes | yes | no |
| LightmapGI, reflection probes, decals | yes | yes | yes (decals new in 4.8) |
| DOF blur | yes | yes | no |
| Auto exposure, TAA, FSR2, DLSS | yes | no | no |
| FSR1 | yes | no (bilinear) | no (bilinear) |
| MSAA, FXAA/SMAA | yes | yes | MSAA yes, SMAA no |
| Particle trails and sub-emitters | yes | yes | no |
| Compositor effects | yes | yes (without "post opaque") | no |
| Texture streaming (fork module) | yes | yes | no |
| Path/ray tracing (fork) | yes | no | no |
| Post-processing module (fork) | yes | yes | no (skipped with a warning) |
| Atmosphere, weather, material layers (fork) | yes | yes | yes |

Part of this (auto exposure, FSR1, sub-emitters) comes from the warning texts and was not checked on a device.

Notable: the renderer name is compared as text in about 40 places (`get_current_rendering_method() == "mobile"`). If `RendererCompositorRD` falls back from Forward+ to Mobile on devices with fewer than 48 textures per stage (`renderer_compositor_rd.cpp`), the stored name stays `forward_plus`. All these checks (for example "SSAO only in Forward+") then get the wrong answer.

## The frame step by step

### 1. Culling (`renderer_scene_cull.cpp`)
- State: dynamic BVH, frustum test with worker threads (`_scene_cull_threaded`, from `threaded_cull_minimum_instances`), optional CPU occlusion test (Embree, baked occluders), visibility ranges, mesh LOD.
- Weakness: every shadow cascade and every shadow light cuts the scene again (`cull.shadows[...]`). Mobile and Compatibility assign the nearest lights to each visible object on the CPU (heap in `_scene_cull`, lines 3150 to 3250), and again every time an object moves (`FLAG_GEOM_LIGHTING_DIRTY`). Forward+ does not have this; it builds clusters on the GPU.
- Ideas: GPU occlusion (HZB) for Forward+ (large); pass on light assignment only on change (test below, `lights_moving`).

### 2. Filling and sorting lists (`_fill_render_list`, `_fill_instance_data`)
- State: one sort key (geometry, material, shader, priority), then instance data into a storage buffer (`SceneState::InstanceData`, all per-object data such as matrix, light indices, lightmap offset). Forward+ counts runs of identical elements and draws them instanced.
- Weakness: Mobile did not do this (comment in the code: "Mobile renderer does not merge draw calls"). Compat has no instance buffer; every matrix and light index goes as an individual uniform (`version_set_uniform` per draw call in `_render_list_template`).
- Improvement: Mobile done. Compat: instance attributes (`glVertexAttribDivisor`) instead of uniforms, see option B.

### 3. Shadows
- State: positional lights use an atlas and redraw only when something changed (`shadow_dirty`). Directional shadows redraw all cascades every frame. The shadow passes are depth passes with their own shader variant; in Forward+ and Mobile they go through the same list logic as the picture.
- Weakness: far cascades change rarely but are drawn every time. This is the largest item in open-world scenes. In the measurement below, with 2000 objects there are 92 shadow calls in Forward+ against 1565 in Mobile (before).
- Idea: update far cascades only every second or fourth frame (option F), in the shared culling part only.

### 4. Lights
- Forward+: cluster builder (`cluster_builder_rd.cpp`) on the GPU, lights, decals and probes in one grid.
- Mobile: per object up to 8 omni, 8 spot, 8 probes/decals, assigned on the CPU, and the count (none, one, several) selects the **pipeline** (specialisation constants). This is why identical objects with a different light count do not fit together, and why less is merged in a scene with many lights (test: `lights`).
- Compat: per object the light indices as a uniform, hard limits from the project settings (`max_lights_per_object`, `max_renderable_lights`).

### 5. Materials and pipelines
- State: ubershader path and asynchronous pipeline compilation (`pipeline_hash_map_rd.h`), on-disk shader cache, shader baker in export. Per scene shader there are 10 versions in Forward+ (+ path tracing capture), 9 in Mobile.
- Weakness: the first frames with new materials run through the ubershader (slower, pop-in on switching). This belongs to "pre-warm shaders at game start" and is solved there.

### 6. Transparency
- State: sorting by depth and priority (`sort_by_reverse_depth_and_priority`); Forward+ additionally has an OIT variant (`oit_resolve.glsl`). Mobile merges the transparent pass into the subpass as long as no screen/depth access is needed.
- Weakness: none that could be solved through the renderer structure. Merging applies here too (the order within a group remains the sort order).

### 7. Reflections and GI
- Reflection probes: shared logic in `light_storage`, update "once" or "always" per probe.
- GI: SDFGI only Forward+, VoxelGI Forward+ and Mobile, LightmapGI all three. All parts lie in `environment/gi.cpp`, separate from the renderer code; this is good and should stay that way (BBLight and path tracing should adhere to it).

### 8. Post-processing
- State: one function `_render_buffers_post_process_and_tonemap` for Forward+ and Mobile; Compat has its own effects (`drivers/gles3/effects`, 1050 lines, only glow, tonemapping, copying). Mobile can do tonemapping as a subpass as long as no glow, DOF or scaling is active.
- Consequence for the fork: new effects (post-processing module, local exposure) run through the compositor and therefore in Forward+ and Mobile, not in Compat. This is documented in `POSTPROCESSING.md`.

### 9. 2D
- State: `renderer_canvas_cull.cpp` is shared. Drawing: `renderer_canvas_render_rd.cpp` (batching, `_render_batch`) and `rasterizer_canvas_gles3.cpp` (second implementation). Both limit lights per object to 15 (`MAX_LIGHTS_PER_ITEM`) and to 256 in total per draw.
- Weakness: 2D light shadows are redrawn every frame (`light_update_shadow`), even if nothing has moved.
- Idea: redraw the shadow of a 2D light only if occluders or the light have changed. Small, but useful only with many lights; measurement pending.

### 10. Memory
- Render buffers (`RenderSceneBuffersRD`) are created per viewport and reused between effects. 4.8 brought texture streaming for Forward+ and Mobile; Compatibility does not have it. Compat always keeps textures and meshes completely in memory.
- Mobile uses 32-bit buffers because of AFBC on Mali (comment in `render_forward_mobile.cpp`).
- Not measured; the fork has `RENDERING_INFO_VIDEO_MEM_USED` for it. An entry in the measuring script is a small addition.

## Measurement

Test project: `tests/renderer_budget`. A synthetic scene (floor, sun with 4 cascades, depending on the scenario meshes, lights, transparency, MultiMesh) and an output line with time, objects, draw calls and triangles. All renderers and scenarios in one table:

```
tools/godot-noa/renderer_budget.sh <godot-binary> [forward_plus,mobile,gl_compatibility] [count]
# cloud with software Vulkan:
xvfb-run -a env VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json BUDGET_ARGS="--frames=8 --warmup=8" \
    tools/godot-noa/renderer_budget.sh <binary> forward_plus,mobile,gl_compatibility 2000 --resolution 320x180
```

On a PC (real GPU): run without `--resolution` and with the default frame count (120 frames after 90 warm-up frames), separately for each GPU (`DRI_PRIME` or `--gpu-index` selects the card). The column `gpu_ms` is real there; `cpu_ms` is the time spent in the renderer on the CPU; `wall_ms` is the total time per frame. `--scenario=mixed --out=a.png` and the same line with a changed setting give pictures to compare.

### Result in the cloud (software Vulkan and software OpenGL, 320x180, 2000 objects)

Counts; times are not meaningful here. View: main pass / shadow pass. "Mobile old" is the state before the change.

| Scenario | F+ calls | Mobile old | **Mobile new** | Compat |
|---|---|---|---|---|
| 2000 objects, 4 meshes, 8 materials | 25 / 92 | 1355 / 1565 | **25 / 92** | 1320 / 1592 |
| 2000 objects, one mesh | 2 / 8 | 1357 / 1622 | **2 / 8** | 1356 / 1624 |
| moving objects | 25 / 92 | 1349 / 1679 | **25 / 92** | 1331 / 1662 |
| transparent (2000) | 1178 / 4 | 1333 / 4 | **1245 / 4** | 1355 / 4 |
| MultiMesh 2000 | 2 / 8 | 2 / 8 | 2 / 8 | 2 / 8 |
| 50 lights, 500 objects | 25 / 71 | 497 / 564 | **174 / 143** | 499 / 560 |
| 8 shadow lights | 25 / 75 | 499 / 555 | **196 / 172** | 497 / 571 |

Reading aid: the triangle and object counts are the same in all columns (for example 1.8 million triangles); only the number of calls differs. With many lights Mobile merges less because the light count selects the pipeline.

Not answerable in the cloud: how much frame time this saves on real hardware. But the call count is exactly the quantity that is expensive on weak CPUs and in the browser.

## How others solve it (public sources)

- **Unity** had three pipelines (Built-in, URP, HDRP). The 2026 strategy: URP becomes the main pipeline, HDRP gets no new features, Built-in is considered deprecated from 6.5; new URP features should not burden build size and runtime if you do not use them ([Unity: Render Pipelines strategy for 2026](https://unity.com/topics/render-pipelines-strategy-for-2026)). So the path is currently toward **one** renderer with parts that can be switched off, not toward several of equal standing.
- **Unreal** has one main renderer with scalability levels and its own mobile path in which auto-instancing is explicitly a mobile feature ([Using Mesh Auto-Instancing on Mobile Devices](https://dev.epicgames.com/documentation/unreal-engine/using-mesh-autoinstancing-on-mobile-devices-in-unreal-engine)); Nanite solves the draw call problem for geometry on the GPU.
- **Godot upstream**: Compatibility is considered "feature complete", parity with Mobile comes at low priority; performance is the top priority ([Rendering priorities, September 2024](https://godotengine.org/article/rendering-priorities-september-2024/)). 4.8 brought texture streaming (F+ and Mobile), decals for Compat and multi-bounce AO ([Dev snapshot 4.8 dev 4](https://godotengine.org/article/dev-snapshot-godot-4-8-dev-4/), [Godot 4.8 report](https://linuxiac.com/godot-4-8-game-engine-released-with-texture-streaming-native-3d-trails/)). These sources make no commitment on GPU-driven rendering or bindless materials. The fork already has a `BindlessBlock` (`bindless_block.h`) in the path tracer, which is not used for the raster renderers.

## Options

Effort in working days of one thread (rough), risk = danger to images or merges with upstream.

| | Option | Benefit | Effort | Risk |
|---|---|---|---|---|
| A | Mobile merges identical objects | high with many identical objects (measured: 1355 → 25 calls) | **done** | low, picture identical in tests, can be switched off |
| B | Compat: instanced drawing with instance attributes | high for web and old hardware (draw calls are the bottleneck there) | high (5 to 10) | medium, many paths (lights, lightmaps, skeletons) |
| C | Central feature table per renderer, queryable from script and in the editor | medium: one truth for hints, project checker and quality levels | low (2 to 3) | low if the old places stay untouched |
| D | Correct the wrong renderer name after fallback in `RendererCompositorRD` | small, but fixes wrong answers of all name checks | very low | low |
| E | Choose the renderer automatically by hardware and fall back (project setting, off) | medium for weak machines; sensible only once a measurement on the AMD iGPU shows where Mobile is faster | medium (3 to 5) | medium, the renderer name is fixed at start |
| F | Update far shadow cascades less often (off, adjustable) | high in open-world scenes | medium (3 to 4) | medium: visible lag of the shadows, so only on request |
| G | Redraw 2D light shadows only on change | small to medium with many 2D lights | low (1 to 2) | low |
| H | GPU culling (HZB occlusion, indirect drawing) in Forward+ | very high in large scenes, complements BBMesh | very high | high (a large change in `render_forward_clustered.cpp`) |
| I | Merge Forward+/Mobile duplicate code | maintenance, no speed | high | high (every upstream update hits both files) |
| J | Parity checker: a script that shows after every upstream merge where only one of the two sides changed | merge safety instead of merging | low (1 to 2) | none |
| K | SRP-Batcher-like shared material buffer or bindless for raster renderers | small: a material change costs only 0.4 to 0.65 µs when recording in RD | very high | high (material system), **not recommended** |
| L | Mobile: checker warnings for settings that leave the tile (project checker) | medium for phone projects | low (1) | none |
| M | Mobile: effects with their own pixel in the tonemapping subpass | medium on tile GPUs, proven only with a measurement | medium (3 to 4) | low to medium |
| N | Mobile: discard unneeded attachments, transient MSAA | probably medium on tile GPUs, **not proven** | low (2) | medium (reading in the next frame) |

Recommendation in this order: **A** (done), then **J**, **D** and **L** (small), then **C**, then **F** and **B** depending on a measurement on a PC. **M** and **N** only with a phone to measure on. Do not build **K**. Plan **H** only when BBMesh needs a GPU culling stage of its own; it should then be built so that Forward+ can use it too, instead of twice. Do not do **I**.

## First step: Mobile merges identical objects (A)

What was changed:

- `render_forward_mobile.cpp`, `_fill_instance_data`: runs of identical elements are counted and stored in `RenderElementInfo::repeat` (as in Forward+). Identical means: the same sort key (geometry, material, shader, LOD, lightmap) without priority and depth layer, **and** the same pipeline specialisation (light count level per type, probes, decals, projector, soft shadows, mirroring). MultiMesh, particles and skeleton/blend-shape meshes are never merged.
- `_render_list_template`: `instance_count = repeat`; afterwards the merged elements are skipped.
- `scene_forward_mobile.glsl`: the vertex shader adds `gl_InstanceIndex` to the base index (not for MultiMesh), passes the index as a flat value (`instance_index_interp`, location 10) to the fragment shader, which reads all object data with it. Instance uniforms in user shaders use the same value (`scene_shader_forward_mobile.cpp`).
- Lightmaps: slice, UV rectangle and index are in the instance buffer per instance, so objects with different slices of the same lightmap texture are merged. The lightmap texture itself is chosen through an index into a texture array; because mobile GPUs may need this index to be uniform within a call, elements with different lightmap textures are never drawn together.
- Project setting `rendering/limits/forward_mobile/merge_identical_instances` (default on). Off = old behaviour.

Checked (software Vulkan): scene `mixed` (400 objects, 6 materials, mirrored copies, transparency, 16 omni and 8 spot lights, 4 with shadows): Mobile with and without merging gives a **pixel-identical** picture; calls 396 → 328, shadow calls 379 → 305. Forward+ is unchanged as well. Not checked: a real GPU, Android (Mali, Adreno), multiview/XR, particle trails, point-size emulation, decals in the `mixed` test (not included). Lightmaps: scene `tests/lightmap_batching` (cloud, software Vulkan) with 1300 objects, each lightmap slice a different colour: Mobile with and without merging **pixel-identical**; one lightmap texture 1300 → 34 calls, 5 textures 1300 → 278, no lightmap 1300 → 34 (Forward+ 34).

To check on a PC: `renderer_budget.sh` for Mobile before and after (setting off/on, see below), compare `mixed` with `--out` in both cases, look at a scene with LightmapGI, decals and skeleton meshes (for example the template `3d_light`).

To start without merging: a file `override.cfg` next to `project.godot` with
```
[rendering]

limits/forward_mobile/merge_identical_instances=false
```

## Same shader, many materials (the SRP Batcher case)

Unity's SRP Batcher makes fast what many objects with **the same shader but different material data** cost: the material values stay permanently in GPU buffers, a material change is only a shift of the buffer offset ([Unity: SRP Batcher](https://docs.unity3d.com/Manual/SRPBatcher.html)). Godot RD already works similarly: every material has its own permanent uniform buffer and a ready uniform set (`material_uniform_set`); a change is a `draw_list_bind_uniform_set`. This was compared with `--scenario=materials` (3848 visible small cubes, one mesh, one shader, `--materials=K` different materials, `--textures=T` own textures per material), 160x90 pixels so that the time of the software GPU hardly counts. `cpu_ms` is the time the renderer needs on the CPU to record the frame (culling, lists, draw commands); the later playback of the commands in the driver is **not** included.

| Renderer | K=1 (same material) | K=64 | K=4000 (every object its own material) | Extra cost per material change |
|---|---|---|---|---|
| Forward+ | 0.95 ms (2 calls) | 1.33 ms | 3.47 ms (3848 calls) | about 0.65 µs per call (drawing and material together) |
| Mobile, merging on | 0.78 ms (2 calls) | 1.18 ms | 2.67 ms | about 0.5 µs |
| Mobile, merging off | 1.53 ms (3848 calls) | | 3.19 ms | **0.43 µs** per material change, plus 0.2 µs per call |
| Compatibility (software OpenGL) | 28.6 ms (3848 calls) | 30.8 ms | 109.7 ms | **about 21 µs** per material change |

With three own textures per material, almost nothing changes in Forward+ and Mobile (3.32 and 3.13 ms at K=4000); in Compatibility it rises to 166.9 ms (about 35 µs per change).

Assessment:

- In Forward+ and Mobile a material change costs about 0.4 to 0.65 µs when recording. With 10,000 different materials in the picture that is 4 to 6 ms. A shared material buffer or bindless could save at most part of it. The cost in the driver (playing back the commands) is not measured here and could be higher; only a run on real hardware shows it.
- **No clear gain, so no rebuild.** The effort would be large (material system, `material_storage.cpp`, both renderers; the path tracer has its own bindless), and every change there hits upstream updates. More important is that identical objects are merged (A, B), because every saved call also saves the material change.
- In Compatibility the change is by far the most expensive, also compared with plain drawing (7.4 µs per call). The absolute numbers come from software OpenGL (Mesa llvmpipe) and are only a hint for real drivers, but the ratio is clear. There, merging pays first, then sorting by material (the sort key already does this).
- New in the measuring project: `--scenario=materials --materials=K --textures=T`. For a PC: the same runs without `--resolution`, preferably with one strong and one weak CPU, and look at `wall_ms` next to `cpu_ms`.

## Compatibility: merging identical objects

Finding (cloud, software OpenGL): 2000 objects, 4 meshes, 8 materials: 1320 draw calls, with a single mesh 1356, `cpu_ms` 313 and 174 against under 1 ms in the RD path. Software OpenGL is not comparable with a GPU here; the difference in draw calls is.

Why it is not simply rebuilt: Compat has no instance buffer. Matrix, previous matrix, AABB decompression, UV scale, light indices, reflection probes, decals and lightmap data are set **as individual uniforms per call** (`_render_list_template`, about 40 `version_set_uniform` places). WebGL2 and GLES3 have no storage buffers in the vertex shader.

A feasible way (option B, worked out): merge only runs of "simple" objects, that is the same sort key, no lightmap, no probes, no decals, no skeleton, the same light indices. The matrices of the runs are written into a continuously written vertex buffer and drawn through the shader's existing MultiMesh path (`glVertexAttribDivisor`, `glDrawElementsInstanced`). This avoids a new shader path; new is only the collecting of runs and the rule for when an object is "simple". Estimate 5 to 8 working days, medium risk (pictures must stay pixel-identical, lights and shadows per object). It acts mainly in the browser and on old devices; so build it only when a web measurement (Chrome, WebGL2) is wanted. With a switch in the project settings, default off until tested.

## On-tile rendering (Mobile)

"On-tile" means: on tile GPUs (phones, Apple chips) a picture stays in the fast tile memory as long as possible and is written to main memory only once. The driver documentation names the means: do not write back attachments that are no longer needed (`storeOp = DONT_CARE`), post-processing as a subpass that reads the picture through an input attachment (it may only read its own pixel), and "transient" attachments that get no main memory at all ([Vulkan Guide: Tile Based Rendering Best Practices](https://docs.vulkan.org/guide/latest/tile_based_rendering_best_practices.html), [Arm: Picking the most efficient load/store operations](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/picking-the-most-efficient-load-store-operations), [Arm: Vulkan subpasses, the good, the bad and the ugly](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/vulkan-subpasses-the-good-the-bad-and-the-ugly)). Nothing was measured here; there is no phone yet. Everything below is in the code.

### What the Mobile renderer already does

- One render pass with two subpasses (`render_forward_mobile.cpp`, `get_color_fbs`, `FB_CONFIG_RENDER_AND_POST_PASS`): subpass 0 draws opaque, sky and transparent (`merge_transparent_pass`); subpass 1 does tonemapping, exposure, brightness/contrast/saturation, colour correction (LUT), debanding and the sRGB conversion. It reads the picture as an input attachment (`blit_pass.input_attachments`) and writes directly to the 2D target (`_post_process_subpass`).
- MSAA is resolved within the pass (resolve attachment). The MSAA buffers for colour and depth are created as "discardable" (`create_texture(..., unique, discardable = true)` in `render_scene_buffers_rd.cpp`). The render graph then sets load and store to `DONT_CARE` and switches to `STORE` as soon as a later command reads the buffer (`_check_discardable_attachment_dependency` in `rendering_device_graph.cpp`).
- Depth is resolved only if a depth override or a shader needs it.

### What leaves the tile

From `_render_scene` in `render_forward_mobile.cpp` (lines 880 to 1010) and `_post_process_subpass`:

| Trigger | Consequence |
|---|---|
| A material reads `hint_screen_texture` or `hint_depth_texture`; in StandardMaterial3D: **refraction** and **proximity fade** (also soft particles) | the transparent pass becomes its own render pass; colour and depth go to main memory and are copied |
| Compositor effect "before transparent" | as above |
| Compositor effect "after transparent" (**our module `post_process`** sets exactly this as soon as a volume is active) | tonemapping leaves the subpass; the colour buffer is written and read again |
| Glow, DOF, scene background "Canvas" | no subpass tonemapping (glow, DOF need neighbouring pixels) |
| FXAA, SMAA | no subpass tonemapping |
| 3D scaling (FSR, bilinear) | different resolution, no subpass tonemapping |
| Reflection probe rendering | no subpass tonemapping (intended) |
| MSAA together with depth access | additional depth resolve |
| Motion vectors (FSR2/MetalFX temporal) | own pass beforehand |
| VRS texture (XR) | subpass only with a special format |
| Debug draw modes | effects off |

In the fork: `post_process` (see above) leaves the tile. `atmosphere`, `weather` and `surface_layers` read neither screen nor depth textures (`hint_screen_texture`/`hint_depth_texture` do not appear in the modules' source), so they are uncritical. The still open modules (light beams, fog zones and other PRs) are not in master and not yet checked: any shader with `hint_depth_texture` or `hint_screen_texture` would split off the transparent pass.

### What does not happen today (code, not measured)

- There is **no** `TEXTURE_USAGE_TRANSIENT_BIT` for render buffers; the code has a TODO for it (`render_scene_buffers_rd.cpp`, line 189).
- The plain colour buffer (`RB_TEX_COLOR`) and the depth buffer (`RB_TEX_DEPTH`) are not discardable. In the subpass path nobody reads the colour buffer after tonemapping, yet it is stored anyway (store op `STORE`), as is the depth buffer without MSAA. That is a whole colour image and a depth image of write traffic per frame that could be saved. Whether and how much it brings on a specific GPU is not proven.

### Proposals (small, switchable)

1. **Checks in the project checker:** a warning for Mobile projects if a setting leaves the tile: glow, DOF, FXAA/SMAA, 3D scaling, canvas background, compositor effects (also `PostProcess` volumes), materials with refraction, proximity fade or `hint_*_texture`. Low effort, no risk. The list is above.
2. **Effects with only their own pixel in the tonemapping subpass:** vignette, film grain, hue and colour correction need no neighbouring pixels and could run in the subpass shader (`tonemapper_subpass`) instead of as a compositor effect. The `post_process` module would switch such effects there on Mobile as long as only these are active. Medium effort (shader variant, module switch). Chromatic aberration and blur do not work; they read neighbouring pixels.
3. **Discard unneeded attachments** (`rendering/mobile/discard_unused_attachments`, off): create colour and depth in the subpass path as discardable, MSAA buffers as transient. The render graph switches to storing automatically if a later command reads, so the risk is mainly that something reads **in the next frame**. This must be measured on a phone; do not build it without a device.
4. Merging refraction and proximity fade on the tile does not exist (depth access works only through a copy). The way out would be a material hint in the checker, not a rebuild.

On the statement "Godot's Mobile renderer already does this in part": that is true. Subpass tonemapping with an input attachment and discardable MSAA buffers are there. Missing are transient attachments and discarding colour and depth, and every compositor effect, ours too, breaks the subpass path.

## Open

- Real GPU times (all three cards) and on an Android device.
- Measuring memory (textures, buffers) per renderer.
- Compat: the instance path (option B) needs its own planning, since skeletons, lightmaps and lights go through uniforms there.
- The feature table above is read from the code. A column "checked on device" is still missing.
